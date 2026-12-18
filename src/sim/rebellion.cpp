#include "sim/rebellion.hpp"

#include "sim/strategy.hpp"
#include "sim/state_formation.hpp"

#include <algorithm>
#include <deque>
#include <fstream>
#include <functional>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/currency.hpp"
#include "sim/date.hpp"
#include "sim/political_events.hpp"
#include "sim/random.hpp"
#include "sim/territory.hpp"

namespace aeternum::sim {

using nlohmann::json;

int RebelCause::value(const std::string& key, int fallback) const {
    const auto it = values.find(key);
    return it == values.end() ? fallback : it->second;
}
int RebelActionRule::value(const std::string& key, int fallback) const {
    const auto it = values.find(key);
    return it == values.end() ? fallback : it->second;
}
const RebelCause* RebellionRules::cause(const std::string& id) const {
    for (const RebelCause& c : causes)
        if (c.id == id) return &c;
    return nullptr;
}
int RebellionRules::get(const std::map<std::string, int>& m, const std::string& key) const {
    const auto it = m.find(key);
    return it == m.end() ? 0 : it->second;
}

namespace {

void read_ints(const json& j, std::map<std::string, int>& out) {
    for (const auto& [k, v] : j.items())
        if (!k.starts_with("$") && v.is_number()) out[k] = v.get<int>();
}

}  // namespace

std::optional<RebellionRules> load_rebellion_rules(const std::filesystem::path& file, geo::IssueLog& log) {
    std::ifstream in(file);
    if (!in) {
        log.error("rebellion.missing", file.generic_string() + ": file mancante");
        return std::nullopt;
    }
    try {
        const json j = json::parse(in);
        RebellionRules r;
        r.update_months = std::max(1, j.value("update_months", 1));
        read_ints(j.at("discontent"), r.discontent);
        read_ints(j.at("thresholds"), r.thresholds);
        read_ints(j.at("organization"), r.organization);
        read_ints(j.at("recruitment"), r.recruitment);
        read_ints(j.at("outcomes"), r.outcomes);
        read_ints(j.at("regime_factor"), r.regime_factor);
        r.unit = j.at("recruitment").value("unit", std::string("infantry"));
        for (const auto& [id, c] : j.at("causes").items()) {
            if (id.starts_with("$")) continue;
            RebelCause x;
            x.id = id;
            x.name = c.at("name").get<std::string>();
            x.kinds = c.value("kinds", std::vector<std::string>{});
            x.available = c.value("available", true);
            x.why = c.value("why", std::string());
            read_ints(c, x.values);
            r.causes.push_back(std::move(x));
        }
        for (const auto& [id, a] : j.at("actions").items()) {
            if (id.starts_with("$")) continue;
            if (id == "cooldown_months") {
                r.cooldown_months = a.get<int>();
                continue;
            }
            RebelActionRule x;
            read_ints(a, x.values);
            r.actions[id] = std::move(x);
        }
        for (const auto& [id, k] : j.at("kinds").items()) {
            if (id.starts_with("$")) continue;
            r.kinds[id] = {id, k.at("name").get<std::string>(), k.at("title").get<std::string>(), k.at("goals").get<std::vector<std::string>>()};
        }
        for (const auto& [id, g] : j.at("goals").items())
            if (!id.starts_with("$")) r.goals[id] = g.get<std::string>();
        // What the rest of the system relies on.
        bool ok = true;
        for (const char* key : {"opposition_from", "min_provinces", "support_from", "leave_below", "movement_from", "insurrection_organization", "insurrection_support",
                                "insurrection_months", "civil_war_men_share", "civil_war_provinces", "dissolve_below", "dissolve_months", "max_movements_per_state",
                                "spread_per_month"})
            if (!r.thresholds.count(key)) {
                log.error("rebellion.invalid", file.generic_string() + ": manca thresholds." + key);
                ok = false;
            }
        for (const RebelCause& c : r.causes)
            for (const std::string& k : c.kinds)
                if (!r.kinds.count(k)) {
                    log.error("rebellion.invalid", file.generic_string() + ": la causa " + c.id + " nomina il tipo sconosciuto " + k);
                    ok = false;
                }
        for (const auto& [id, k] : r.kinds)
            for (const std::string& g : k.goals)
                if (!r.goals.count(g)) {
                    log.error("rebellion.invalid", file.generic_string() + ": il tipo " + id + " nomina l'obiettivo sconosciuto " + g);
                    ok = false;
                }
        for (const char* a : {"repress", "arrest", "concede", "autonomy", "negotiate", "amnesty", "accept_demands"})
            if (!r.actions.count(a)) {
                log.error("rebellion.invalid", file.generic_string() + ": manca l'azione " + std::string(a));
                ok = false;
            }
        if (!ok) return std::nullopt;
        return r;
    } catch (const std::exception& e) {
        log.error("rebellion.invalid", file.generic_string() + ": " + e.what());
        return std::nullopt;
    }
}

namespace {

// --- small helpers -------------------------------------------------------------------------------------------------

const world::Nation* nation_of(const GameState& s, const std::string& tag) { return s.campaign.nation(tag); }

std::string state_name(const GameState& s, const std::string& tag) {
    const world::Nation* n = nation_of(s, tag);
    return n ? n->name : tag;
}

// "san_marino" -> "San Marino": the id of a province is its Italian name in lower case.
std::string province_label(const std::string& id) {
    std::string out = id;
    bool start = true;
    for (char& c : out) {
        if (c == '_' || c == '-') {
            c = ' ';
            start = true;
            continue;
        }
        if (start && c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        start = false;
    }
    return out;
}

const std::string& holder(const world::ProvinceState& p) { return p.controller.empty() ? p.owner : p.controller; }

int development(const GameState& s, const std::string& province) {
    const auto it = s.provinces.find(province);
    return it == s.provinces.end() ? 0 : it->second.development;
}

std::string family_of(const RebellionContext& c, const GameState& s, const std::string& tag) {
    const auto p = s.polities.find(tag);
    if (!c.statehood || p == s.polities.end()) return "other";
    const RegimeInfo* i = c.statehood->regime(p->second.regime);
    return i ? i->family : "other";
}

void add_legitimacy(GameState& s, const std::string& tag, int delta) {
    if (auto p = s.polities.find(tag); p != s.polities.end()) p->second.legitimacy = std::clamp(p->second.legitimacy + delta, 0, 1000);
}
void add_stability(GameState& s, const std::string& tag, std::int64_t delta) {
    if (auto c = s.countries.find(tag); c != s.countries.end()) c->second.stability = std::clamp<std::int64_t>(c->second.stability + delta, -3000, 3000);
}

PoliticalEvent event_of(const GameState& s, const RebelMovement& m, const std::string& kind, const std::string& cause) {
    PoliticalEvent e;
    e.state = m.state;
    e.kind = kind;
    e.movement = m.id;
    e.conflict = m.civil_war;
    e.cause = cause;
    if (const auto id = s.identities.find(m.state); id != s.identities.end()) e.government_before = e.government_after = id->second.government;
    return e;
}

void record(GameState& s, const RebelMovement& m, const std::string& kind, const std::string& cause, std::vector<std::string> consequences = {},
            const std::string& province = {}) {
    PoliticalEvent e = event_of(s, m, kind, cause);
    e.consequences = std::move(consequences);
    e.province = province;
    record_political_event(s, std::move(e));
    s.log.push_back({s.today, "rebellion", m.state, m.name + ": " + cause});
}

// Provinces of each state, by id (one pass over the campaign).
std::map<std::string, std::vector<std::string>> provinces_by_state(const GameState& s) {
    std::map<std::string, std::vector<std::string>> out;
    for (const auto& [id, p] : s.campaign.provinces)
        if (!p.owner.empty()) out[p.owner].push_back(id);
    return out;
}

std::vector<std::string> neighbours_of(const RebellionContext& c, const std::string& province) {
    std::vector<std::string> out;
    if (!c.graph) return out;
    const int v = c.graph->index(province);
    if (v < 0) return out;
    for (const int n : c.graph->neighbours(v)) out.push_back(c.graph->id(n));
    return out;
}

// Who has an army where: province -> owners (one pass over the armies).
std::map<std::string, std::set<std::string>> armies_by_province(const GameState& s) {
    std::map<std::string, std::set<std::string>> out;
    for (const auto& [id, a] : s.armies)
        if (!a.regiments.empty()) out[a.province].insert(a.owner);
    return out;
}

int months_between(int from, int to) { return (to - from) / 30; }

}  // namespace

// --- queries ---------------------------------------------------------------------------------------------------------

int discontent_of(const GameState& s, const std::string& province) {
    const auto it = s.discontent.find(province);
    return it == s.discontent.end() ? 0 : it->second.value;
}

std::vector<const RebelMovement*> movements_of(const GameState& s, const std::string& tag, bool active_only) {
    std::vector<const RebelMovement*> out;
    for (const auto& [id, m] : s.movements)
        if (m.state == tag && (!active_only || m.active())) out.push_back(&m);
    std::stable_sort(out.begin(), out.end(), [](const RebelMovement* a, const RebelMovement* b) { return a->active() > b->active(); });
    return out;
}

int rebel_men(const GameState& s, const RebelMovement& m) {
    int men = 0;
    const std::string side = m.side();
    for (const auto& [id, a] : s.armies)
        if (a.owner == side) men += a.men();
    return men;
}

int rebel_regiments(const GameState& s, const RebelMovement& m) {
    int n = 0;
    const std::string side = m.side();
    for (const auto& [id, a] : s.armies)
        if (a.owner == side) n += static_cast<int>(a.regiments.size());
    return n;
}

std::vector<std::string> provinces_held_by(const GameState& s, const RebelMovement& m) {
    std::vector<std::string> out;
    const std::string side = m.side();
    for (const auto& [id, p] : s.campaign.provinces)
        if (p.controller == side) out.push_back(id);
    return out;
}

int state_men(const GameState& s, const std::string& tag) {
    int men = 0;
    for (const auto& [id, a] : s.armies)
        if (a.owner == tag) men += a.men();
    return men;
}

int home_men(const GameState& s, const std::string& tag) {
    int men = 0;
    for (const auto& [id, a] : s.armies)
        if (a.owner == tag)
            if (const world::ProvinceState* p = s.campaign.state(a.province); p && p->owner == tag) men += a.men();
    return men;
}

int rebel_capacity(const GameState& s, const RebellionContext& c, const RebelMovement& m) {
    const RebellionRules& r = *c.rules;
    std::int64_t dev = 0;
    for (const std::string& p : m.provinces) dev += development(s, p);
    std::int64_t men = dev * r.get(r.recruitment, "men_per_development") * m.support / 1000 * std::max(m.organization, 300) / 1000;
    for (const std::string& p : provinces_held_by(s, m)) men += static_cast<std::int64_t>(development(s, p)) * r.get(r.recruitment, "men_per_development") * r.get(r.recruitment, "held_factor") / 1000;
    const int unit_men = c.military && c.military->unit(r.unit) ? c.military->unit(r.unit)->men : 1000;
    return static_cast<int>(std::min<std::int64_t>(men, static_cast<std::int64_t>(r.get(r.recruitment, "max_regiments")) * unit_men));
}

const CivilWar* civil_war_of(const GameState& s, const std::string& tag) {
    for (const auto& [id, w] : s.civil_wars)
        if (w.state == tag && w.status != "ended") return &w;
    return nullptr;
}
bool in_civil_war(const GameState& s, const std::string& tag) { return civil_war_of(s, tag) != nullptr; }
bool has_armed_movement(const GameState& s, const std::string& tag) {
    for (const auto& [id, m] : s.movements)
        if (m.state == tag && m.armed()) return true;
    return false;
}

std::vector<const RebelMovement*> independence_candidates(const GameState& s) {
    std::vector<const RebelMovement*> out;
    for (const auto& [id, m] : s.movements)
        if (m.kind == "independence" && std::find(m.goals.begin(), m.goals.end(), "independence") != m.goals.end() && m.outcome.find("autonomia") != std::string::npos)
            out.push_back(&m);
    return out;
}

std::string stage_name(const std::string& stage) {
    if (stage == "opposition") return "opposizione organizzata";
    if (stage == "movement") return "movimento ribelle";
    if (stage == "insurrection") return "insurrezione armata";
    if (stage == "civil_war") return "guerra civile";
    if (stage == "ended") return "concluso";
    return stage;
}
std::string kind_name(const RebellionRules& r, const std::string& kind) {
    const auto it = r.kinds.find(kind);
    return it == r.kinds.end() ? kind : it->second.name;
}
std::string cause_name(const RebellionRules& r, const std::string& cause) {
    const RebelCause* c = r.cause(cause);
    return c ? c->name : cause == "concessions" ? "concessioni" : cause;
}

// --- discontent ----------------------------------------------------------------------------------------------------

void update_discontent(GameState& s, const RebellionContext& c) {
    const RebellionRules& r = *c.rules;
    const auto cause = [&](const char* id) -> const RebelCause* {
        const RebelCause* x = r.cause(id);
        return x && x->available ? x : nullptr;
    };
    // What each state brings to all its provinces, once.
    struct StateTerms {
        std::vector<std::pair<std::string, int>> terms;
        int factor = 1000;
        int loyalty_term = 0;  // only where its armies stand
        std::string capital;
    };
    std::map<std::string, StateTerms> states;
    std::map<std::string, bool> losing;
    for (const WarRecord& w : s.war_records) {
        if (!at_war(s, w.a, w.b)) continue;
        if (w.losses_a > w.losses_b) losing[w.a] = true;
        if (w.losses_b > w.losses_a) losing[w.b] = true;
    }
    std::map<std::string, int> last_regime;
    for (const PoliticalEvent& e : s.political_events)
        if (e.kind == "regime") last_regime[e.state] = e.day;
    for (const world::Nation& n : s.campaign.nations) {
        StateTerms t;
        t.capital = n.capital;
        const auto add = [&](const char* id, int v) {
            if (v != 0) t.terms.push_back({id, v});
        };
        const auto ce = s.countries.find(n.tag);
        const auto po = s.polities.find(n.tag);
        if (const RebelCause* x = cause("stability"); x && ce != s.countries.end() && ce->second.stability < 0)
            add("stability", static_cast<int>(std::min<std::int64_t>(x->value("max"), -ce->second.stability * x->value("per_point") / 1000)));
        if (po != s.polities.end()) {
            const Polity& p = po->second;
            if (const RebelCause* x = cause("legitimacy"); x && p.legitimacy < x->value("below")) add("legitimacy", (x->value("below") - p.legitimacy) * x->value("max") / std::max(1, x->value("below")));
            if (const RebelCause* x = cause("crisis")) add("crisis", std::clamp(p.crisis.level, 0, 3) * x->value("per_level"));
            if (const RebelCause* x = cause("centralization"); x && p.centralization > x->value("above"))
                add("centralization", (p.centralization - x->value("above")) * x->value("max") / std::max(1, 1000 - x->value("above")));
            if (const RebelCause* x = cause("army_loyalty"); x && p.army_loyalty < x->value("below"))
                t.loyalty_term = (x->value("below") - p.army_loyalty) * x->value("max") / std::max(1, x->value("below"));
        }
        if (const RebelCause* x = cause("taxes"); x && ce != s.countries.end()) add("taxes", ce->second.tax_level >= 2 ? x->value("high") : ce->second.tax_level == 0 ? x->value("low") : 0);
        if (const RebelCause* x = cause("war_losses"); x && losing.count(n.tag)) add("war_losses", x->value("value"));
        if (const RebelCause* x = cause("contested_succession"))
            if (const auto k = s.contests.find(n.tag); k != s.contests.end()) add("contested_succession", k->second.civil_war ? x->value("civil_war") : x->value("value"));
        if (const RebelCause* x = cause("regime_change"))
            if (const auto l = last_regime.find(n.tag); l != last_regime.end() && s.today - l->second <= x->value("months") * 30) add("regime_change", x->value("value"));
        if (const RebelCause* x = cause("bankruptcy"); x && ce != s.countries.end() && !ce->second.credit_open(s.today)) add("bankruptcy", x->value("value"));
        // The form of government: by regime, else by family.
        const std::string regime = po == s.polities.end() ? std::string() : po->second.regime;
        if (r.regime_factor.count(regime)) t.factor = r.regime_factor.at(regime);
        else if (const std::string f = family_of(c, s, n.tag); r.regime_factor.count(f)) t.factor = r.regime_factor.at(f);
        states[n.tag] = std::move(t);
    }
    const auto armies = armies_by_province(s);
    // Provinces next to a revolt: held by a side in arms, or supporting a movement in arms.
    std::set<std::string> in_revolt;
    for (const auto& [id, m] : s.movements)
        if (m.armed()) in_revolt.insert(m.provinces.begin(), m.provinces.end());
    for (const auto& [id, p] : s.campaign.provinces)
        if (is_rebel_side(p.controller)) in_revolt.insert(id);
    const int rise_max = r.get(r.discontent, "rise_max"), fall = r.get(r.discontent, "fall");
    const int damping = r.get(r.discontent, "garrison_damping"), autonomy_damping = r.get(r.discontent, "autonomy_damping");
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner.empty()) continue;
        const auto st = states.find(p.owner);
        if (st == states.end()) continue;
        std::vector<std::pair<std::string, int>> terms = st->second.terms;
        const auto add = [&](const char* cid, int v) {
            if (v != 0) terms.push_back({cid, v});
        };
        if (const RebelCause* x = cause("occupation"); x && !p.controller.empty() && p.controller != p.owner && !is_rebel_side(p.controller)) add("occupation", x->value("value"));
        if (const RebelCause* x = cause("devastation"))
            if (const auto city = s.cities.find(id); city != s.cities.end() && city->second.level > 0) add("devastation", std::min(x->value("max"), city->second.level * x->value("per_level")));
        if (const RebelCause* x = cause("shortage"))
            if (const auto pe = s.provinces.find(id); pe != s.provinces.end() && pe->second.supply_permille < 1000)
                add("shortage", std::min(x->value("max"), (1000 - pe->second.supply_permille) / std::max(1, x->value("divisor"))));
        const bool autonomous = s.discontent.count(id) && s.discontent.at(id).autonomy != 0;
        const auto damp = [&](int v) { return autonomous ? v * autonomy_damping / 1000 : v; };
        if (const RebelCause* x = cause("ceded"))
            if (const auto from = s.ceded_from.find(id); from != s.ceded_from.end() && from->second != p.owner) add("ceded", damp(x->value("value")));
        if (const RebelCause* x = cause("local_power"); x && !p.local_authority.empty()) add("local_power", damp(x->value("value")));
        for (auto& [cid, v] : terms)
            if (cid == "centralization") v = damp(v);
        const auto here = armies.find(id);
        const bool garrisoned = here != armies.end() && here->second.count(p.owner);
        if (st->second.loyalty_term > 0 && (garrisoned || id == st->second.capital)) add("army_loyalty", st->second.loyalty_term);
        if (const RebelCause* x = cause("neighbours"); x && !in_revolt.count(id))
            for (const std::string& n : neighbours_of(c, id))
                if (in_revolt.count(n)) {
                    if (const world::ProvinceState* q = s.campaign.state(n); q && q->owner == p.owner) {
                        add("neighbours", x->value("value"));
                        break;
                    }
                }
        Discontent& d = s.discontent[id];
        if (d.resentment > 0) add("repression", d.resentment);
        int positive = 0, negative = 0;
        for (const auto& [cid, v] : terms) (v > 0 ? positive : negative) += v;
        negative -= d.relief;
        if (d.relief > 0) terms.push_back({"concessions", -d.relief});
        d.target = std::clamp(positive * st->second.factor / 1000 + negative, 0, 1000);
        if (d.target > d.value) d.value += std::min(d.target - d.value, garrisoned ? rise_max * damping / 1000 : rise_max);
        else d.value -= std::min(d.value - d.target, fall);
        d.resentment = std::max(0, d.resentment - r.get(r.discontent, "resentment_fade"));
        d.relief = std::max(0, d.relief - r.get(r.discontent, "relief_fade"));
        std::stable_sort(terms.begin(), terms.end(), [](const auto& a, const auto& b) { return std::abs(a.second) > std::abs(b.second); });
        d.causes = std::move(terms);
    }
    // Nothing to remember: not saved.
    for (auto it = s.discontent.begin(); it != s.discontent.end();) {
        const Discontent& d = it->second;
        const world::ProvinceState* p = s.campaign.state(it->first);
        if (!p || p->owner.empty() || (d.value == 0 && d.target == 0 && d.resentment == 0 && d.relief == 0 && d.autonomy == 0)) it = s.discontent.erase(it);
        else ++it;
    }
}

namespace {

// The kind a province's discontent calls for: the kind its causes weigh most on ("" = none).
std::string dominant_kind(const RebellionRules& r, const Discontent& d) {
    std::map<std::string, int> weight;
    for (const auto& [cid, v] : d.causes) {
        if (v <= 0) continue;
        if (const RebelCause* x = r.cause(cid))
            for (const std::string& k : x->kinds) weight[k] += v;
    }
    std::string best;
    int top = 0;
    for (const auto& [k, w] : weight)
        if (w > top) {
            top = w;
            best = k;
        }
    return best;
}

// Whether a province's discontent feeds a movement of this kind: one of its positive causes is of that kind.
bool feeds(const RebellionRules& r, const Discontent& d, const std::string& kind) {
    for (const auto& [cid, v] : d.causes)
        if (v > 0)
            if (const RebelCause* x = r.cause(cid); x && std::find(x->kinds.begin(), x->kinds.end(), kind) != x->kinds.end()) return true;
    return false;
}

std::vector<std::string> top_causes(const RebellionRules& r, const std::vector<std::string>& provinces, const GameState& s, const std::string& kind) {
    std::map<std::string, int> weight;
    for (const std::string& p : provinces)
        if (const auto d = s.discontent.find(p); d != s.discontent.end())
            for (const auto& [cid, v] : d->second.causes)
                if (v > 0) weight[cid] += v;
    std::vector<std::pair<int, std::string>> order;
    for (const auto& [cid, w] : weight) {
        const RebelCause* x = r.cause(cid);
        const bool of_kind = x && std::find(x->kinds.begin(), x->kinds.end(), kind) != x->kinds.end();
        order.push_back({of_kind ? w * 2 : w, cid});  // its own kind's causes first
    }
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    std::vector<std::string> out;
    for (std::size_t i = 0; i < order.size() && i < 4; ++i) out.push_back(order[i].second);
    return out;
}

// Connected groups of these provinces (the graph's land links), each sorted; without a graph each is alone.
std::vector<std::vector<std::string>> components(const RebellionContext& c, const std::set<std::string>& provinces) {
    std::vector<std::vector<std::string>> out;
    std::set<std::string> seen;
    for (const std::string& start : provinces) {
        if (seen.count(start)) continue;
        std::vector<std::string> group;
        std::deque<std::string> queue{start};
        seen.insert(start);
        while (!queue.empty()) {
            const std::string p = queue.front();
            queue.pop_front();
            group.push_back(p);
            for (const std::string& n : neighbours_of(c, p))
                if (provinces.count(n) && !seen.count(n)) {
                    seen.insert(n);
                    queue.push_back(n);
                }
        }
        std::sort(group.begin(), group.end());
        out.push_back(std::move(group));
    }
    return out;
}

// The leader a movement can have without inventing anyone: the leader of the faction of the state it speaks for.
std::uint64_t leader_for(const GameState& s, const std::string& tag, const std::string& kind) {
    const auto p = s.polities.find(tag);
    if (p == s.polities.end()) return 0;
    const Faction* best = nullptr;
    for (const Faction& f : p->second.factions) {
        if (f.leader == 0 || f.kind == "crown") continue;
        const auto ch = s.characters.find(f.leader);
        if (ch == s.characters.end() || !ch->second.alive()) continue;
        const bool fits = kind == "feudal" ? f.kind == "nobility" : kind == "military" ? f.kind == "military" : kind == "political" ? f.support_regime < 500 : false;
        if (!fits) continue;
        if (!best || f.support_government < best->support_government || (f.support_government == best->support_government && f.id < best->id)) best = &f;
    }
    return best ? best->leader : 0;
}

std::string movement_name(const GameState& s, const RebellionRules& r, const std::string& kind, const std::string& origin, std::uint64_t claimant) {
    const auto k = r.kinds.find(kind);
    std::string name = k == r.kinds.end() ? "Movimento di {province}" : k->second.title;
    if (const auto at = name.find("{province}"); at != std::string::npos) name.replace(at, 10, province_label(origin));
    if (const auto at = name.find("{claimant}"); at != std::string::npos) {
        const auto ch = s.characters.find(claimant);
        name.replace(at, 10, ch == s.characters.end() ? std::string("pretendente") : ch->second.name);
    }
    return name;
}

}  // namespace

// --- founding, insurrection, civil war ---------------------------------------------------------------------------

std::uint64_t found_movement(GameState& s, const RebellionContext& c, const std::string& tag, const std::string& kind, const std::vector<std::string>& provinces,
                             const std::vector<std::string>& causes) {
    const RebellionRules& r = *c.rules;
    RebelMovement m;
    m.id = s.next_movement_id++;
    m.state = tag;
    m.kind = kind;
    m.stage = "opposition";
    m.founded = m.stage_since = s.today;
    m.causes = causes;
    if (const auto k = r.kinds.find(kind); k != r.kinds.end()) m.goals = k->second.goals;
    m.origin = provinces.empty() ? std::string() : provinces.front();
    m.provinces = provinces;
    std::sort(m.provinces.begin(), m.provinces.end());
    m.provinces.erase(std::unique(m.provinces.begin(), m.provinces.end()), m.provinces.end());
    int sum = 0;
    for (const std::string& p : m.provinces) sum += discontent_of(s, p);
    m.support = m.provinces.empty() ? 0 : sum / static_cast<int>(m.provinces.size());
    m.organization = 100;
    if (kind == "dynastic")
        if (const auto k = s.contests.find(tag); k != s.contests.end()) m.claimant = m.leader = k->second.claimant;
    if (m.leader == 0) m.leader = leader_for(s, tag, kind);
    // A political movement takes the orientation of a republic of its age (statehood.json), if there is one.
    if (kind == "political" && c.statehood)
        for (const Ideology* i : available_ideologies(*c.statehood, s.date().year, "republic"))
            if (i->id != "custom") m.ideology = i->id;
    m.name = movement_name(s, r, kind, m.origin, m.claimant);
    std::string causes_text;
    for (const std::string& x : m.causes) causes_text += (causes_text.empty() ? "" : ", ") + cause_name(r, x);
    std::vector<std::string> consequences{kind_name(r, kind) + " in " + std::to_string(m.provinces.size()) + (m.provinces.size() == 1 ? " provincia" : " province")};
    if (m.leader != 0 && s.characters.count(m.leader)) consequences.push_back("guidato da " + s.characters.at(m.leader).name);
    const std::uint64_t id = m.id;
    s.movements[id] = std::move(m);
    record(s, s.movements.at(id), "movement_founded", "nasce per " + (causes_text.empty() ? std::string("cause non registrate") : causes_text), consequences, s.movements.at(id).origin);
    return id;
}

namespace {

// ED-3.2B: the ended autonomist movement of `tag` whose autonomous region (provinces still owned and autonomous)
// touches `group`, if it did not already found a state; the one ended last.
RebelMovement* region_to_reactivate(GameState& s, const std::string& tag, const std::vector<std::string>& group) {
    RebelMovement* best = nullptr;
    for (auto& [id, m] : s.movements) {
        if (m.state != tag || m.active() || m.kind != "independence") continue;
        bool founder = false;
        for (const auto& [t, sid] : s.identities) founder = founder || sid.origin_movement == id;
        if (founder) continue;
        bool touches = false;
        for (const std::string& p : group) {
            const auto d = s.discontent.find(p);
            touches = touches || (std::binary_search(m.provinces.begin(), m.provinces.end(), p) && d != s.discontent.end() && d->second.autonomy != 0);
        }
        if (touches && (!best || m.ended > best->ended)) best = &m;
    }
    return best;
}

// The region's movement takes up its cause again: the same identity, origin, goals and autonomy; a new opposition.
void reactivate(GameState& s, RebelMovement& m, const std::vector<std::string>& group) {
    std::vector<std::string> provinces = m.provinces;
    provinces.insert(provinces.end(), group.begin(), group.end());
    std::sort(provinces.begin(), provinces.end());
    provinces.erase(std::unique(provinces.begin(), provinces.end()), provinces.end());
    std::erase_if(provinces, [&](const std::string& p) {
        const world::ProvinceState* ps = s.campaign.state(p);
        return !ps || ps->owner != m.state;
    });
    m.provinces = provinces;
    m.stage = "opposition";
    m.stage_since = s.today;
    m.ended = 0;
    m.outcome.clear();
    m.relation = "hostile";
    m.weak_months = m.strong_months = 0;
    m.organization = std::max(m.organization, 100);
    int sum = 0;
    for (const std::string& p : m.provinces) sum += discontent_of(s, p);
    m.support = m.provinces.empty() ? 0 : sum / static_cast<int>(m.provinces.size());
    record(s, m, "movement_reactivated", "l'autonomia non basta più: il movimento torna attivo",
           {std::to_string(m.provinces.size()) + (m.provinces.size() == 1 ? " provincia" : " province"), "malcontento medio " + std::to_string(m.support / 10) + "%"}, m.origin);
}

// A province of the movement (or one it holds) where it can gather: no army of the state there; the origin first.
std::string gathering_place(const GameState& s, const RebelMovement& m, const std::map<std::string, std::set<std::string>>& armies) {
    std::vector<std::string> places;
    for (const std::string& p : provinces_held_by(s, m)) places.push_back(p);
    if (!m.origin.empty()) places.push_back(m.origin);
    for (const std::string& p : m.provinces) places.push_back(p);
    for (const std::string& p : places) {
        const world::ProvinceState* ps = s.campaign.state(p);
        if (!ps || ps->owner != m.state) continue;
        const auto here = armies.find(p);
        if (here != armies.end() && here->second.count(m.state)) continue;
        return p;
    }
    return {};
}

// One regiment of the rules' unit for the movement: into its army standing at `place`, or a new army there.
bool raise_regiment(GameState& s, const RebellionContext& c, RebelMovement& m, const std::string& place) {
    if (!c.military || place.empty()) return false;
    const UnitType* u = c.military->unit(c.rules->unit);
    if (!u) return false;
    const std::string side = m.side();
    Army* army = nullptr;
    for (auto& [id, a] : s.armies)
        if (a.owner == side && a.province == place && a.battle == 0 && !a.moving() && !a.retreating) {
            army = &a;
            break;
        }
    if (!army) {
        // A new army of the side: men of the movement's provinces, armed by them; no treasury pays for it.
        Army a;
        a.id = s.next_army_id++;
        a.owner = side;
        a.province = place;
        a.arrived = s.today;
        a.km_per_day = u->km_per_day;
        army = &s.armies.emplace(a.id, std::move(a)).first->second;
    }
    Regiment reg;
    reg.id = s.next_regiment_id++;
    reg.type = u->id;
    reg.men = reg.max_men = u->men;
    reg.morale = reg.max_morale = u->morale;
    reg.km_per_day = u->km_per_day;
    army->regiments.push_back(reg);
    army->km_per_day = std::min(army->km_per_day, u->km_per_day);
    m.raised += u->men;
    return true;
}

}  // namespace

ActionResult start_insurrection(GameState& s, const RebellionContext& c, std::uint64_t id) {
    auto it = s.movements.find(id);
    if (it == s.movements.end() || !it->second.active()) return {false, "movimento inesistente"};
    RebelMovement& m = it->second;
    if (m.armed()) return {false, "già in armi"};
    if (!c.military || !c.military->unit(c.rules->unit)) return {false, "nessuna regola militare: il movimento non può armarsi"};
    const auto armies = armies_by_province(s);
    const std::string place = gathering_place(s, m, armies);
    if (place.empty()) return {false, "nessuna provincia del movimento libera da eserciti dello Stato"};
    m.stage = "insurrection";
    m.stage_since = s.today;
    m.relation = "hostile";
    const int unit_men = c.military->unit(c.rules->unit)->men;
    const int capacity = rebel_capacity(s, c, m) / std::max(1, unit_men);
    const int first = std::max(c.rules->get(c.rules->recruitment, "first_regiments_min"), capacity / 2);
    for (int i = 0; i < first; ++i) raise_regiment(s, c, m, place);
    record(s, m, "insurrection", "il movimento prende le armi", {"organizzazione " + std::to_string(m.organization / 10) + "%, sostegno " + std::to_string(m.support / 10) + "%"},
           place);
    record(s, m, "rebel_army", "si forma un esercito ribelle", {std::to_string(rebel_regiments(s, m)) + " reggimenti, " + std::to_string(rebel_men(s, m)) + " uomini"}, place);
    s.changes.owners = true;
    return {true, ""};
}

void start_civil_war(GameState& s, const RebellionContext& /*context*/, std::uint64_t id, const std::string& cause) {
    auto it = s.movements.find(id);
    if (it == s.movements.end() || !it->second.armed()) return;
    RebelMovement& m = it->second;
    if (m.stage == "civil_war") return;
    m.stage = "civil_war";
    m.stage_since = s.today;
    // A civil war already running in the state: the movement joins its side.
    for (auto& [wid, w] : s.civil_wars)
        if (w.state == m.state && w.status != "ended") {
            w.movements.push_back(m.id);
            for (const std::string& g : m.goals)
                if (std::find(w.goals.begin(), w.goals.end(), g) == w.goals.end()) w.goals.push_back(g);
            m.civil_war = wid;
            record(s, m, "civil_war", "si unisce alla guerra civile in corso", {"coalizione di " + std::to_string(w.movements.size()) + " movimenti"});
            return;
        }
    CivilWar w;
    w.id = s.next_civil_war_id++;
    w.state = m.state;
    w.cause = cause;
    w.status = "active";
    w.started = w.last_change = s.today;
    if (const auto ident = s.identities.find(m.state); ident != s.identities.end()) w.government = ident->second.government;
    w.movements = {m.id};
    w.goals = m.goals;
    // The rebels' government, where their cause has one: a provisional government, a pretender's court, a junta.
    std::string where = state_name(s, m.state);
    if (const StateIdentity* ident = identity_of(s, m.state); ident && !ident->short_name.empty()) where = ident->short_name;
    if (m.kind == "political") w.rival_government = "Governo provvisorio di " + where;
    else if (m.kind == "dynastic" && s.characters.count(m.claimant)) w.rival_government = "Corte del pretendente " + s.characters.at(m.claimant).name;
    else if (m.kind == "military") w.rival_government = "Giunta militare di " + where;
    else if (m.kind == "independence") w.rival_government = "Governo provvisorio di " + province_label(m.origin);
    w.rival_leader = m.leader;
    m.civil_war = w.id;
    s.civil_wars[w.id] = w;
    std::vector<std::string> consequences{"governo ufficiale: " + state_name(s, m.state)};
    if (!w.rival_government.empty()) consequences.push_back("governo rivale: " + w.rival_government);
    record(s, m, "civil_war", "inizia la guerra civile: " + cause, consequences);
    add_stability(s, m.state, -500);
}

namespace {

void return_provinces(GameState& s, const RebelMovement& m, const std::string& to_owner_text) {
    const std::string side = m.side();
    TerritorialEvent header;  // ED-3.5
    header.kind = "rebel_withdrawal";
    header.category = "military";
    header.state = side;
    header.recipient = m.state;
    header.cause = to_owner_text.empty() ? "il movimento lascia le province che teneva" : to_owner_text;
    TerritoryScope territorial(s, header);
    for (auto& [id, p] : s.campaign.provinces) {
        if (p.controller != side) continue;
        const std::string before = p.controller;
        p.controller.clear();
        s.taken_from.erase(id);
        record_province_change(s, id, {s.today, "controller", 0, 0, before, {}});
    }
    for (auto it = s.occupations.begin(); it != s.occupations.end();) it = it->second.tag == side ? s.occupations.erase(it) : std::next(it);
    s.changes.owners = true;
}

// The armies of a side: given to the state (the rebels become its government) or disbanded. An army in a battle is
// taken out of it first: the battle goes on with the others, or ends with no one left on that side.
void settle_armies(GameState& s, const RebelMovement& m, bool to_state) {
    const std::string side = m.side();
    std::vector<std::uint64_t> ids;
    for (const auto& [id, a] : s.armies)
        if (a.owner == side) ids.push_back(id);
    for (const std::uint64_t id : ids) {
        Army& a = s.armies.at(id);
        if (a.battle != 0) {
            if (auto b = s.battles.find(a.battle); b != s.battles.end()) {
                auto& at = b->second.attackers;
                auto& de = b->second.defenders;
                at.erase(std::remove(at.begin(), at.end(), id), at.end());
                de.erase(std::remove(de.begin(), de.end(), id), de.end());
            }
            a.battle = 0;
        }
        if (to_state) {
            a.owner = m.state;
            a.order = ArmyOrder{};
            a.retreating = false;
        } else {
            for (auto& [cid, cm] : s.commanders)
                if (cm.army == id) cm.army = 0;
            s.armies.erase(id);
        }
    }
    // A battle left with no one on a side is over.
    for (auto it = s.battles.begin(); it != s.battles.end();) {
        if (!it->second.attackers.empty() && !it->second.defenders.empty()) {
            ++it;
            continue;
        }
        for (const std::uint64_t a : it->second.attackers)
            if (auto x = s.armies.find(a); x != s.armies.end()) x->second.battle = 0;
        for (const std::uint64_t a : it->second.defenders)
            if (auto x = s.armies.find(a); x != s.armies.end()) x->second.battle = 0;
        it = s.battles.erase(it);
    }
    s.changes.owners = true;
}

void finish_civil_war(GameState& s, RebelMovement& m, const std::string& outcome) {
    if (m.civil_war == 0) return;
    auto w = s.civil_wars.find(m.civil_war);
    if (w == s.civil_wars.end()) return;
    bool others = false;
    for (const std::uint64_t id : w->second.movements)
        if (id != m.id && s.movements.count(id) && s.movements.at(id).armed()) others = true;
    if (others) return;  // the coalition fights on
    w->second.status = "ended";
    w->second.ended = s.today;
    w->second.outcome = outcome;
}

// The goals of the movement carried out (a victory, or demands accepted).
std::vector<std::string> carry_out(GameState& s, const RebellionContext& c, RebelMovement& m) {
    std::vector<std::string> done;
    const std::string& tag = m.state;
    if (m.kind == "popular") {
        if (auto ce = s.countries.find(tag); ce != s.countries.end() && ce->second.tax_level > 0) {
            ce->second.tax_level = 0;
            done.push_back("imposte ridotte al livello più basso");
        }
        for (const std::string& p : m.provinces) s.discontent[p].relief += c.rules->get(c.rules->outcomes, "compromise_relief");
        if (c.politics && c.dynasty && s.polities.count(tag)) {
            replace_government(s, *c.politics, *c.dynasty, tag, "imposto dalla rivolta popolare");
            done.push_back("nuovo governo");
        }
    } else if (m.kind == "independence" || m.kind == "feudal") {
        for (const std::string& p : m.provinces) s.discontent[p].autonomy = s.today;
        done.push_back("autonomia a " + std::to_string(m.provinces.size()) + (m.provinces.size() == 1 ? " provincia" : " province"));
        if (m.kind == "feudal")
            if (auto po = s.polities.find(tag); po != s.polities.end()) {
                po->second.centralization = std::max(-1000, po->second.centralization - 300);
                done.push_back("potere centrale limitato");
            }
        if (m.kind == "independence") done.push_back("indipendenza non ancora possibile: la regione ottiene l'autonomia, lo Stato resta proprietario");
    } else if (m.kind == "dynastic") {
        const std::uint64_t who = m.claimant ? m.claimant : m.leader;
        if (who != 0 && s.characters.count(who) && s.characters.at(who).alive()) {
            const auto court = s.courts.find(tag);
            if (court == s.courts.end() || court->second.ruler != who) {
                install_head(s, tag, who, court == s.courts.end() || court->second.title.empty() ? std::string("sovrano") : court->second.title, false);
                s.contests.erase(tag);
                done.push_back(s.characters.at(who).name + " prende il trono");
            }
        }
    } else if (m.kind == "political" || m.kind == "military") {
        if (c.politics && c.dynasty && s.polities.count(tag)) {
            const std::string regime = s.polities.at(tag).regime;
            std::string to;
            if (m.kind == "military" && c.politics->regime("military_government")) to = "military_government";
            else if (const RegimeRule* rr = c.politics->regime(regime); rr && !rr->overthrow_to.empty() && rr->overthrow_to != regime) to = rr->overthrow_to;
            if (!to.empty()) {
                const RegimeRule* next = c.politics->regime(to);
                const bool republic = next && next->coalitions;
                install_head(s, tag, republic ? 0 : m.leader, republic ? next->name : (m.kind == "military" ? "capo del governo militare" : "signore"), republic);
                change_regime(s, *c.politics, *c.dynasty, tag, to, "vittoria della " + kind_name(*c.rules, m.kind));
                done.push_back("nuovo regime: " + (next ? next->name : to));
                if (!m.ideology.empty())
                    if (auto ident = s.identities.find(tag); ident != s.identities.end() && c.statehood) (void)set_ideology(s, *c.statehood, tag, m.ideology, "orientamento dei vincitori");
            } else {
                replace_government(s, *c.politics, *c.dynasty, tag, "imposto dai vincitori");
                done.push_back("nuovo governo");
            }
        }
    }
    return done;
}

}  // namespace

void end_conflict(GameState& s, const RebellionContext& c, std::uint64_t id, const std::string& outcome, const std::string& why) {
    auto it = s.movements.find(id);
    if (it == s.movements.end() || !it->second.active()) return;
    RebelMovement& m = it->second;
    const RebellionRules& r = *c.rules;
    const bool was_armed = m.armed();
    const std::string side = m.side();
    if (outcome == "government") {
        settle_armies(s, m, false);
        return_provinces(s, m, "");
        for (const std::string& p : m.provinces) {
            Discontent& d = s.discontent[p];
            d.value = std::max(0, d.value - r.get(r.outcomes, "defeat_relief"));
            d.resentment += r.get(r.outcomes, "defeat_resentment");
        }
        add_stability(s, m.state, r.get(r.outcomes, "government_victory_stability"));
        add_legitimacy(s, m.state, r.get(r.outcomes, "government_victory_legitimacy"));
        if (m.kind == "dynastic")
            if (auto k = s.contests.find(m.state); k != s.contests.end() && k->second.claimant == m.claimant) k->second.support = 0;  // the claim fades (sim/succession)
        m.outcome = "sconfitto dal governo";
        finish_civil_war(s, m, "vittoria del governo");
        record(s, m, was_armed ? "government_victory" : "movement_ended", why, {"il movimento è sconfitto", "lo Stato resta lo stesso: proprietà e confini invariati"});
        m.stage = "ended";
        m.ended = s.today;
        m.organization = 0;
        return;
    }
    if (outcome == "rebels" && m.kind == "independence" && c.states) {
        // ED-3.3: the victory founds the state the movement fought for, if it meets the requirements.
        const StateContext sc{c.states, c.statehood, c.politics, c.dynasty, c.economy, c.military, c.graph, c.rules, nullptr};
        const ChangeResult founded = found_from_movement(s, sc, id);
        if (founded.ok) return;
        s.log.push_back({s.today, "rebellion", m.state, m.name + ": vittoria senza fondazione di uno Stato (" + founded.reason + ")"});
    }
    if (outcome == "rebels") {
        const bool take_power = m.kind == "dynastic" || m.kind == "political" || m.kind == "military";
        std::vector<std::string> done = carry_out(s, c, m);
        settle_armies(s, m, take_power);
        return_provinces(s, m, "");
        add_legitimacy(s, m.state, r.get(r.outcomes, "rebel_victory_legitimacy"));
        if (take_power) done.push_back("gli eserciti ribelli passano allo Stato");
        else done.push_back("gli eserciti ribelli si sciolgono");
        done.push_back(m.kind == "independence" ? "nessun nuovo Stato: requisiti di fondazione non soddisfatti" : "la rivolta cambia il governo dello stesso Stato: nessun nuovo Stato");
        m.outcome = m.kind == "independence" || m.kind == "feudal" ? "vittoria: autonomia ottenuta" : "vittoria";
        finish_civil_war(s, m, "vittoria dei ribelli");
        record(s, m, "rebel_victory", why, done);
        m.stage = "ended";
        m.ended = s.today;
        return;
    }
    // A compromise: concessions, an amnesty, the armies home; the movement lives on as an organised opposition.
    settle_armies(s, m, false);
    return_provinces(s, m, "");
    std::vector<std::string> done{"concessioni nelle province del movimento", "amnistia per i ribelli", "eserciti ribelli sciolti"};
    for (const std::string& p : m.provinces) {
        Discontent& d = s.discontent[p];
        d.relief += r.get(r.outcomes, "compromise_relief");
        d.resentment = 0;
    }
    if (m.kind == "popular")
        if (auto ce = s.countries.find(m.state); ce != s.countries.end() && ce->second.tax_level > 0) {
            --ce->second.tax_level;
            done.push_back("imposte abbassate di un livello");
        }
    if (m.kind == "independence" || m.kind == "feudal") {
        for (const std::string& p : m.provinces) s.discontent[p].autonomy = s.today;
        done.push_back("autonomia concessa");
    }
    finish_civil_war(s, m, "compromesso");
    m.stage = "movement";
    m.stage_since = s.today;
    m.organization = std::min(m.organization, r.get(r.outcomes, "compromise_organization"));
    m.relation = "truce";
    m.civil_war = 0;
    m.strong_months = 0;
    record(s, m, "compromise", why, done);
}

// --- the month of the movements ----------------------------------------------------------------------------------

void update_movements(GameState& s, const RebellionContext& c) {
    const RebellionRules& r = *c.rules;
    const auto by_state = provinces_by_state(s);
    const int opposition_from = r.get(r.thresholds, "opposition_from"), support_from = r.get(r.thresholds, "support_from");
    const int leave_below = r.get(r.thresholds, "leave_below");
    // 1. Births: connected discontented provinces of one kind, with no movement of that kind there yet.
    for (const auto& [tag, provinces] : by_state) {
        if (s.campaign.nation(tag) == nullptr) continue;
        int active = 0;
        for (const auto& [id, m] : s.movements) active += m.state == tag && m.active() ? 1 : 0;
        std::map<std::string, std::set<std::string>> by_kind;
        for (const std::string& p : provinces) {
            const auto d = s.discontent.find(p);
            if (d == s.discontent.end() || d->second.value < opposition_from) continue;
            // ED-3.2B: in an autonomous province with a grievance of its own, discontent finds the region's institutions:
            // it feeds its autonomist movement whatever cause weighs most.
            const std::string kind = d->second.autonomy != 0 && feeds(r, d->second, "independence") ? std::string("independence") : dominant_kind(r, d->second);
            if (!kind.empty() && kind != "dynastic") by_kind[kind].insert(p);  // a dynastic movement is born of a contest (below)
        }
        for (const auto& [kind, set] : by_kind) {
            for (const std::vector<std::string>& group : components(c, set)) {
                if (active >= r.get(r.thresholds, "max_movements_per_state")) break;
                if (static_cast<int>(group.size()) < r.get(r.thresholds, "min_provinces")) continue;
                bool covered = false;
                for (const auto& [id, m] : s.movements)
                    if (m.state == tag && m.active() && m.kind == kind)
                        for (const std::string& p : group)
                            if (std::binary_search(m.provinces.begin(), m.provinces.end(), p)) covered = true;
                if (covered) continue;
                ++active;
                if (kind == "independence")
                    if (RebelMovement* old = region_to_reactivate(s, tag, group)) {
                        reactivate(s, *old, group);
                        continue;
                    }
                // The most discontented first: the origin.
                std::vector<std::string> order = group;
                std::stable_sort(order.begin(), order.end(), [&](const std::string& a, const std::string& b) { return discontent_of(s, a) > discontent_of(s, b); });
                found_movement(s, c, tag, kind, order, top_causes(r, group, s, kind));
            }
        }
    }
    // A contest for the throne that became a civil war: the pretender's party takes the field.
    for (const auto& [tag, k] : s.contests) {
        if (!k.civil_war || !s.characters.count(k.claimant)) continue;
        bool exists = false;
        for (const auto& [id, m] : s.movements)
            if (m.state == tag && m.active() && m.kind == "dynastic" && m.claimant == k.claimant) exists = true;
        if (exists) continue;
        const auto st = by_state.find(tag);
        if (st == by_state.end()) continue;
        std::vector<std::string> order;
        for (const std::string& p : st->second)
            if (discontent_of(s, p) >= support_from) order.push_back(p);
        if (order.empty()) {
            // No province discontented enough: the pretender's party gathers where the crown is weakest (the most discontented).
            std::string best;
            for (const std::string& p : st->second)
                if (best.empty() || discontent_of(s, p) > discontent_of(s, best)) best = p;
            if (!best.empty()) order.push_back(best);
        }
        std::stable_sort(order.begin(), order.end(), [&](const std::string& a, const std::string& b) { return discontent_of(s, a) > discontent_of(s, b); });
        if (order.empty()) continue;
        const std::uint64_t id = found_movement(s, c, tag, "dynastic", order, {"contested_succession"});
        RebelMovement& m = s.movements.at(id);
        m.organization = std::max(m.organization, r.get(r.thresholds, "insurrection_organization"));
        m.stage = "movement";
        if (start_insurrection(s, c, id).ok) start_civil_war(s, c, id, "contesa per il trono diventata guerra civile");
    }
    const auto armies = armies_by_province(s);
    std::vector<std::uint64_t> ids;
    for (const auto& [id, m] : s.movements)
        if (m.active()) ids.push_back(id);
    for (const std::uint64_t id : ids) {
        if (!s.movements.count(id) || !s.movements.at(id).active()) continue;
        RebelMovement& m = s.movements.at(id);
        // 2. Provinces: those calmed down leave, up to spread_per_month neighbours that share its causes join.
        std::vector<std::string> left;
        std::vector<std::string> kept;
        for (const std::string& p : m.provinces) {
            const world::ProvinceState* ps = s.campaign.state(p);
            const bool held = ps && ps->controller == m.side();
            // ED-3.2B: an autonomous province stays with its autonomist movement however calm: it is the region's
            // territory, which outlives the movement's dissolution (sim/state_formation autonomous_regions).
            const auto d = s.discontent.find(p);
            const bool region = m.kind == "independence" && d != s.discontent.end() && d->second.autonomy != 0;
            if (ps && ps->owner == m.state && (held || region || discontent_of(s, p) >= leave_below)) kept.push_back(p);
            else left.push_back(p);
        }
        if (!left.empty() && !kept.empty()) {
            m.provinces = kept;
            record(s, m, "movement_lost_support", "perde il sostegno di " + std::to_string(left.size()) + (left.size() == 1 ? " provincia" : " province"), left);
        } else if (!left.empty()) {
            m.provinces.clear();
        }
        std::vector<std::pair<int, std::string>> candidates;
        std::set<std::string> seen(m.provinces.begin(), m.provinces.end());
        for (const std::string& p : m.provinces)
            for (const std::string& n : neighbours_of(c, p)) {
                if (seen.count(n)) continue;
                seen.insert(n);
                const world::ProvinceState* ps = s.campaign.state(n);
                const auto d = s.discontent.find(n);
                if (!ps || ps->owner != m.state || d == s.discontent.end() || d->second.value < support_from || !feeds(r, d->second, m.kind)) continue;
                // A government army there keeps the movement out.
                if (const auto here = armies.find(n); here != armies.end() && here->second.count(m.state)) continue;
                candidates.push_back({-d->second.value, n});
            }
        std::sort(candidates.begin(), candidates.end());
        std::vector<std::string> joined;
        for (std::size_t i = 0; i < candidates.size() && static_cast<int>(i) < r.get(r.thresholds, "spread_per_month"); ++i) joined.push_back(candidates[i].second);
        if (!joined.empty()) {
            m.provinces.insert(m.provinces.end(), joined.begin(), joined.end());
            std::sort(m.provinces.begin(), m.provinces.end());
            record(s, m, "movement_spread", "si diffonde a " + std::to_string(joined.size()) + (joined.size() == 1 ? " provincia vicina" : " province vicine"), joined, joined.front());
        }
        // 3. Support and organisation.
        int sum = 0;
        for (const std::string& p : m.provinces) sum += discontent_of(s, p);
        m.support = m.provinces.empty() ? 0 : sum / static_cast<int>(m.provinces.size());
        int change = std::clamp((m.support - opposition_from) / std::max(1, r.get(r.organization, "divisor")), -r.get(r.organization, "loss_max"), r.get(r.organization, "gain_max"));
        int garrisons = 0;
        for (const std::string& p : m.provinces)
            if (const auto here = armies.find(p); here != armies.end() && here->second.count(m.state)) ++garrisons;
        change -= std::min(r.get(r.organization, "garrison_max"), garrisons * r.get(r.organization, "per_garrison"));
        if (m.leader != 0 && s.characters.count(m.leader) && s.characters.at(m.leader).alive()) change += r.get(r.organization, "leader");
        else m.leader = m.kind == "dynastic" ? m.leader : 0;
        m.organization = std::clamp(m.organization + change, 0, 1000);
        // ED-3.2B: only an unarmed movement is judged by its support (a war fought on did not count towards dissolving it
        // the month after a compromise).
        m.weak_months = !m.armed() && m.support < r.get(r.thresholds, "dissolve_below") ? m.weak_months + 1 : 0;
        // 4. Stages.
        if (!m.armed()) {
            if (m.provinces.empty() || m.weak_months >= r.get(r.thresholds, "dissolve_months")) {
                // ED-3.2B: the cause is told apart (development telemetry, the card): provinces calmed or a weak support.
                m.outcome = m.provinces.empty() ? "sciolto: il malcontento si è spento" : "sciolto: sostegno troppo debole per " + std::to_string(m.weak_months) + " mesi";
                record(s, m, "movement_ended", m.outcome, {});
                m.stage = "ended";
                m.ended = s.today;
                continue;
            }
            if (m.stage == "opposition" && m.organization >= r.get(r.thresholds, "movement_from")) {
                m.stage = "movement";
                m.stage_since = s.today;
                record(s, m, "movement_founded", "l'opposizione diventa un movimento ribelle organizzato", {"organizzazione " + std::to_string(m.organization / 10) + "%"});
            } else if (m.stage == "movement" && m.relation != "truce" && m.organization >= r.get(r.thresholds, "insurrection_organization") &&
                       m.support >= r.get(r.thresholds, "insurrection_support") && months_between(m.stage_since, s.today) >= r.get(r.thresholds, "insurrection_months")) {
                (void)start_insurrection(s, c, m.id);
            } else if (m.relation == "truce" && months_between(m.stage_since, s.today) >= c.rules->cooldown_months * 2) {
                m.relation = "hostile";  // a truce does not last for ever
            }
            continue;
        }
        // 5. In arms: recruitment from what it holds and who supports it, never without end.
        const int men = rebel_men(s, m);
        const UnitType* u = c.military ? c.military->unit(r.unit) : nullptr;
        const int in_arms = months_between(m.stage_since, s.today);  // the month it rose has its first regiments already
        if (u && in_arms > 0 && in_arms % std::max(1, r.get(r.recruitment, "months_per_regiment")) == 0 && men + u->men <= rebel_capacity(s, c, m)) {
            if (raise_regiment(s, c, m, gathering_place(s, m, armies)))
                record(s, m, "rebel_army", "nuovo reggimento ribelle", {std::to_string(rebel_men(s, m)) + " uomini in armi"});
        }
        const std::vector<std::string> held = provinces_held_by(s, m);
        const int gov = home_men(s, m.state);  // ED-3.2B: the forces on its own soil, not those fighting abroad
        const world::Nation* n = s.campaign.nation(m.state);
        const bool capital = n && !n->capital.empty() && s.campaign.state(n->capital) && s.campaign.state(n->capital)->controller == m.side();
        const int now_men = rebel_men(s, m);
        // 6. Outcomes. A dynastic war follows its contest (sim/succession decides the throne).
        if (m.kind == "dynastic" && m.claimant != 0) {
            const auto k = s.contests.find(m.state);
            const auto court = s.courts.find(m.state);
            if (k == s.contests.end() || k->second.claimant != m.claimant) {
                const bool won = court != s.courts.end() && court->second.ruler == m.claimant;
                end_conflict(s, c, m.id, won ? "rebels" : "government", won ? "il pretendente ha preso il trono" : "la contesa per il trono è finita");
                continue;
            }
            auto& contest = s.contests.at(m.state);
            contest.support = std::clamp(contest.support + static_cast<int>(held.size()) * 20 - (now_men == 0 ? 100 : 0), 0, 1000);
            if (capital) contest.support = 1000;  // the capital in the pretender's hands: the contest is decided next month
        }
        if (now_men == 0 && held.empty() && months_between(m.stage_since, s.today) >= 1) {
            end_conflict(s, c, m.id, "government", "gli eserciti ribelli sono distrutti e nessuna provincia resta ai ribelli");
            continue;
        }
        const int owned = static_cast<int>(by_state.count(m.state) ? by_state.at(m.state).size() : 0);
        m.strong_months = (static_cast<std::int64_t>(now_men) * 1000 >= static_cast<std::int64_t>(gov) * r.get(r.outcomes, "win_men_ratio") && !held.empty()) ? m.strong_months + 1 : 0;
        const bool victory = capital || (owned > 0 && static_cast<int>(held.size()) * 1000 >= owned * r.get(r.outcomes, "win_share")) || m.strong_months >= r.get(r.outcomes, "win_months");
        if (victory && m.kind != "dynastic") {
            end_conflict(s, c, m.id, "rebels", capital ? "i ribelli prendono la capitale" : m.strong_months >= r.get(r.outcomes, "win_months") ? "l'esercito dello Stato non può più resistere" : "i ribelli tengono metà dello Stato");
            continue;
        }
        // 7. An insurrection becomes a civil war.
        if (m.stage == "insurrection" &&
            (static_cast<std::int64_t>(now_men) * 1000 >= static_cast<std::int64_t>(gov) * r.get(r.thresholds, "civil_war_men_share") ||
             static_cast<int>(held.size()) >= r.get(r.thresholds, "civil_war_provinces") || capital)) {
            start_civil_war(s, c, m.id, capital ? "la capitale è in mano ai ribelli" : static_cast<int>(held.size()) >= r.get(r.thresholds, "civil_war_provinces") ? "i ribelli tengono più province" : "le forze ribelli valgono quelle dello Stato");
        }
        // 8. A stalemate: nothing changes hands for months and neither side is much stronger.
        if (m.civil_war != 0)
            if (auto w = s.civil_wars.find(m.civil_war); w != s.civil_wars.end() && w->second.status != "ended") {
                const std::int64_t ratio = gov > 0 ? static_cast<std::int64_t>(now_men) * 1000 / gov : 10000;
                const bool quiet = months_between(w->second.last_change, s.today) >= r.get(r.outcomes, "stalemate_months");
                // ED-3.2B: a war frozen for stalemate_long_months is a stalemate whatever the forces on paper (a state whose
                // armies never come, rebels too weak to move): it does not go on for ever without consequences.
                const int frozen = r.get(r.outcomes, "stalemate_long_months");
                const bool long_frozen = frozen > 0 && months_between(w->second.last_change, s.today) >= frozen;
                if (w->second.status == "active" && quiet && (long_frozen || (ratio >= r.get(r.outcomes, "stalemate_low") && ratio <= r.get(r.outcomes, "stalemate_high")))) {
                    w->second.status = "stalemate";
                    const int months = long_frozen ? frozen : r.get(r.outcomes, "stalemate_months");
                    record(s, m, "stalemate", long_frozen ? "la guerra civile è congelata" : "la guerra civile è in stallo", {"nessuna battaglia né provincia presa da " + std::to_string(months) + " mesi"});
                } else if (w->second.status == "stalemate" && !quiet) {
                    w->second.status = "active";
                }
            }
    }
    // 9. Movements of one kind side by side merge; a movement whose provinces fall apart splits.
    for (const std::uint64_t a : ids)
        for (const std::uint64_t b : ids) {
            if (a >= b || !s.movements.count(a) || !s.movements.count(b)) continue;
            RebelMovement& x = s.movements.at(a);
            RebelMovement& y = s.movements.at(b);
            if (!x.active() || !y.active() || x.state != y.state || x.kind != y.kind || x.kind == "dynastic") continue;
            if (x.armed() && y.armed() && x.civil_war != y.civil_war) continue;  // two revolts in arms on different fronts stay apart
            bool touching = false;
            for (const std::string& p : y.provinces) {
                if (std::binary_search(x.provinces.begin(), x.provinces.end(), p)) touching = true;
                for (const std::string& n : neighbours_of(c, p))
                    if (std::binary_search(x.provinces.begin(), x.provinces.end(), n)) touching = true;
            }
            if (!touching) continue;
            // The larger (or the armed one) takes the other in.
            const bool x_keeps = x.armed() != y.armed() ? x.armed() : x.provinces.size() >= y.provinces.size();
            RebelMovement& keep = x_keeps ? x : y;
            RebelMovement& gone = x_keeps ? y : x;
            for (const std::string& p : gone.provinces) keep.provinces.push_back(p);
            std::sort(keep.provinces.begin(), keep.provinces.end());
            keep.provinces.erase(std::unique(keep.provinces.begin(), keep.provinces.end()), keep.provinces.end());
            keep.organization = std::max(keep.organization, gone.organization);
            keep.linked.push_back(gone.id);
            const std::string side = gone.side(), into = keep.side();
            if (gone.armed() && keep.armed()) {
                for (auto& [aid, army] : s.armies)
                    if (army.owner == side) army.owner = into;
                for (auto& [pid, p] : s.campaign.provinces)
                    if (p.controller == side) p.controller = into;
            } else if (gone.armed()) {
                settle_armies(s, gone, false);
                return_provinces(s, gone, "");
            }
            gone.outcome = "unito a " + keep.name;
            gone.stage = "ended";
            gone.ended = s.today;
            gone.linked.push_back(keep.id);
            finish_civil_war(s, gone, "unito a un altro movimento");
            record(s, keep, "movement_merged", "assorbe " + gone.name, {std::to_string(keep.provinces.size()) + " province"});
        }
    for (const std::uint64_t id : ids) {
        if (!s.movements.count(id)) continue;
        RebelMovement& m = s.movements.at(id);
        if (!m.active() || m.armed() || m.organization >= 400 || m.kind == "dynastic") continue;
        std::vector<std::vector<std::string>> parts = components(c, std::set<std::string>(m.provinces.begin(), m.provinces.end()));
        if (parts.size() < 2) continue;
        std::stable_sort(parts.begin(), parts.end(), [](const auto& a, const auto& b) { return a.size() > b.size(); });
        if (static_cast<int>(parts[1].size()) < r.get(r.thresholds, "min_provinces")) continue;
        m.provinces = parts[0];
        const std::vector<std::string> causes = m.causes;
        const std::string kind = m.kind, name = m.name;
        const std::uint64_t parent = m.id;
        const int organization = m.organization;
        const std::uint64_t child = found_movement(s, c, s.movements.at(parent).state, kind, parts[1], causes);
        s.movements.at(child).organization = organization / 2;
        s.movements.at(child).linked.push_back(parent);
        s.movements.at(parent).linked.push_back(child);
        record(s, s.movements.at(parent), "movement_split", "si divide: nasce " + s.movements.at(child).name, parts[1]);
    }
}

// --- the government's actions -------------------------------------------------------------------------------------

namespace {

// Men of the state in the movement's provinces against the movement's own: the force ratio, thousandths.
int force_ratio(const GameState& s, const RebelMovement& m) {
    int gov = 0;
    std::set<std::string> where(m.provinces.begin(), m.provinces.end());
    for (const auto& [id, a] : s.armies)
        if (a.owner == m.state && where.count(a.province)) gov += a.men();
    const int rebels = std::max(1, rebel_men(s, m) + m.organization * 5);  // an unarmed movement still has its people
    return static_cast<int>(std::min<std::int64_t>(10000, static_cast<std::int64_t>(gov) * 1000 / rebels));
}

bool gov_present(const GameState& s, const RebelMovement& m) {
    std::set<std::string> where(m.provinces.begin(), m.provinces.end());
    for (const auto& [id, a] : s.armies)
        if (a.owner == m.state && where.count(a.province) && !a.regiments.empty()) return true;
    return false;
}

std::string money_text(std::int64_t v) { return std::to_string(v); }

std::string cost_text(const RebelActionRule& a) {
    std::string out;
    if (const int v = a.value("stability"); v != 0) out += (out.empty() ? "" : ", ") + std::string("stabilità ") + std::to_string(v / 1000) + "," + std::to_string(std::abs(v) % 1000 / 100);
    if (const int v = a.value("legitimacy"); v != 0) out += (out.empty() ? "" : ", ") + std::string("legittimità ") + std::to_string(v / 10) + "%";
    return out.empty() ? "nessun costo diretto" : out;
}

}  // namespace

std::vector<RebelAction> rebel_actions(const GameState& s, const RebellionContext& c, const std::string& tag, std::uint64_t id) {
    std::vector<RebelAction> out;
    const auto it = s.movements.find(id);
    if (it == s.movements.end() || it->second.state != tag || !it->second.active()) return out;
    const RebelMovement& m = it->second;
    const RebellionRules& r = *c.rules;
    const bool cooling = m.last_action != 0 && months_between(m.last_action, s.today) < r.cooldown_months;
    const auto action = [&](const char* aid, const char* label, std::string requirements, std::string consequence, std::string why_not) {
        RebelAction a;
        a.id = aid;
        a.label = label;
        a.requirements = std::move(requirements);
        a.consequence = std::move(consequence);
        a.cost = cost_text(r.actions.at(aid));
        if (cooling && why_not.empty()) why_not = "il governo ha già agito su questo movimento negli ultimi " + std::to_string(r.cooldown_months) + " mesi";
        a.enabled = why_not.empty();
        a.reason = std::move(why_not);
        out.push_back(std::move(a));
    };
    const RebelActionRule& rp = r.actions.at("repress");
    action("repress", "Reprimere", "un esercito dello Stato in una provincia del movimento; il movimento non in armi",
           "riuscita (probabilità dal rapporto di forze, ora " + std::to_string(force_ratio(s, m) / 10) + "%): organizzazione " + std::to_string(rp.value("organization") / 10) +
               "%, malcontento " + std::to_string(rp.value("discontent") / 10) + " punti, risentimento +" + std::to_string(rp.value("resentment") / 10) +
               "; fallita: organizzazione +" + std::to_string(rp.value("fail_organization") / 10) + "%, risentimento +" + std::to_string(rp.value("fail_resentment") / 10),
           m.armed() ? "il movimento è in armi: si combatte sul campo" : !gov_present(s, m) ? "nessun esercito dello Stato nelle province del movimento" : "");
    const RebelActionRule& ar = r.actions.at("arrest");
    const bool leader = m.leader != 0 && s.characters.count(m.leader) && s.characters.at(m.leader).alive() && m.kind != "dynastic";
    action("arrest", "Arrestare i capi", "un capo noto del movimento (non un pretendente); il movimento non in armi",
           "riuscita: il capo è arrestato, organizzazione " + std::to_string(ar.value("organization") / 10) + "%, risentimento +" + std::to_string(ar.value("resentment") / 10) +
               "; fallita: organizzazione +" + std::to_string(ar.value("fail_organization") / 10) + "%",
           m.armed() ? "il movimento è in armi" : !leader ? "nessun capo noto da arrestare" : "");
    const RebelActionRule& co = r.actions.at("concede");
    const bool taxable = m.kind == "popular" && s.countries.count(tag) && s.countries.at(tag).tax_level > 0;
    action("concede", "Concedere", m.kind == "popular" ? "imposte sopra il livello più basso" : "un movimento aristocratico o popolare",
           (m.kind == "popular" ? std::string("imposte giù di un livello, ") : m.kind == "feudal" ? std::string("accentramento giù di ") + std::to_string(-co.value("centralization") / 10) + " punti, " : std::string()) +
               "sollievo " + std::to_string(co.value("relief") / 10) + " punti nelle sue province, organizzazione " + std::to_string(co.value("organization") / 10) + "%",
           m.kind == "popular" ? (taxable ? "" : "le imposte sono già al livello più basso") : m.kind == "feudal" ? "" : "nessuna concessione prevista per questo tipo di movimento");
    const RebelActionRule& au = r.actions.at("autonomy");
    action("autonomy", "Concedere autonomia", "un movimento indipendentista o aristocratico",
           "le sue province ottengono l'autonomia: le cause locali pesano meno; organizzazione " + std::to_string(au.value("organization") / 10) +
               "%; nessun effetto sulle entrate (l'economia non simula l'autonomia)",
           m.kind == "independence" || m.kind == "feudal" ? "" : "solo per movimenti indipendentisti o aristocratici");
    const RebelActionRule& ne = r.actions.at("negotiate");
    action("negotiate", "Negoziare la resa", "un movimento in armi",
           "accettata se le forze ribelli valgono almeno il " + std::to_string(ne.value("accept_from") / 10) +
               "% di quelle dello Stato o la guerra è in stallo: compromesso (concessioni, amnistia, eserciti sciolti); rifiutata: legittimità " +
               std::to_string(ne.value("legitimacy_refused") / 10) + "%",
           m.armed() ? "" : "il movimento non è in armi");
    const RebelActionRule& am = r.actions.at("amnesty");
    action("amnesty", "Amnistia", "organizzazione del movimento sotto il " + std::to_string(am.value("max_organization") / 10) + "%; non durante una guerra civile",
           "organizzazione " + std::to_string(am.value("organization") / 10) + "%, risentimento " + std::to_string(am.value("resentment") / 10) +
               "; un'insurrezione depone le armi e torna movimento",
           m.stage == "civil_war" ? "durante una guerra civile si negozia" : m.organization > am.value("max_organization") ? "il movimento è troppo organizzato per accettarla" : "");
    action("accept_demands", "Accogliere le richieste", "nessuno",
           "gli obiettivi del movimento sono attuati come dopo una sua vittoria; nessun nuovo Stato (fase ED-3.3)",
           m.kind == "religious" ? "nessuna politica religiosa simulata da cambiare" : "");
    return out;
}

ActionResult rebel_action(GameState& s, const RebellionContext& c, const std::string& tag, std::uint64_t id, const std::string& action) {
    const std::vector<RebelAction> list = rebel_actions(s, c, tag, id);
    const auto found = std::find_if(list.begin(), list.end(), [&](const RebelAction& a) { return a.id == action; });
    if (found == list.end()) return {false, "azione sconosciuta"};
    if (!found->enabled) return {false, found->reason};
    RebelMovement& m = s.movements.at(id);
    const RebellionRules& r = *c.rules;
    const RebelActionRule& a = r.actions.at(action);
    m.last_action = s.today;
    add_stability(s, tag, a.value("stability"));
    add_legitimacy(s, tag, a.value("legitimacy"));
    Rng rng = Rng::stream(s.seed, "rebellion:" + action + ":" + std::to_string(id), s.today);
    const auto chance = [&](const RebelActionRule& x) {
        return std::clamp(x.value("base") + (force_ratio(s, m) - 1000) * x.value("ratio_weight") / 1000, x.value("min"), x.value("max"));
    };
    if (action == "repress") {
        const bool ok = rng.range(0, 999) < chance(a);
        if (ok) {
            m.organization = std::max(0, m.organization + a.value("organization"));
            for (const std::string& p : m.provinces) {
                Discontent& d = s.discontent[p];
                d.value = std::clamp(d.value + a.value("discontent"), 0, 1000);
                d.resentment += a.value("resentment");
            }
            record(s, m, "repression", "il governo reprime il movimento", {"riuscita: organizzazione al " + std::to_string(m.organization / 10) + "%", "risentimento nelle sue province"});
        } else {
            m.organization = std::min(1000, m.organization + a.value("fail_organization"));
            for (const std::string& p : m.provinces) s.discontent[p].resentment += a.value("fail_resentment");
            add_legitimacy(s, tag, a.value("legitimacy"));
            record(s, m, "repression", "il governo tenta di reprimere il movimento", {"fallita: il movimento si rafforza", "risentimento nelle sue province"});
        }
        // Repression is seen in the whole state: the other movements gain support where it was felt.
        return {true, ok ? "" : "repressione fallita"};
    }
    if (action == "arrest") {
        const bool ok = rng.range(0, 999) < chance(a);
        if (ok) {
            const std::string who = s.characters.at(m.leader).name;
            if (auto pp = s.political.find(m.leader); pp != s.political.end()) pp->second.exiled = true;
            s.characters.at(m.leader).note += (s.characters.at(m.leader).note.empty() ? "" : "; ") + std::string("arrestato il ") + format_it(s.date());
            m.leader = 0;
            m.organization = std::max(0, m.organization + a.value("organization"));
            for (const std::string& p : m.provinces) s.discontent[p].resentment += a.value("resentment");
            record(s, m, "arrest", "arrestato il capo " + who, {"organizzazione al " + std::to_string(m.organization / 10) + "%"});
        } else {
            m.organization = std::min(1000, m.organization + a.value("fail_organization"));
            record(s, m, "arrest", "il capo sfugge all'arresto", {"il movimento si rafforza"});
        }
        return {true, ok ? "" : "arresto fallito"};
    }
    if (action == "concede") {
        std::vector<std::string> done;
        if (m.kind == "popular")
            if (auto ce = s.countries.find(tag); ce != s.countries.end() && ce->second.tax_level > 0) {
                --ce->second.tax_level;
                done.push_back("imposte abbassate di un livello");
            }
        if (m.kind == "feudal")
            if (auto po = s.polities.find(tag); po != s.polities.end()) {
                po->second.centralization = std::max(-1000, po->second.centralization + a.value("centralization"));
                done.push_back("meno accentramento");
            }
        for (const std::string& p : m.provinces) s.discontent[p].relief += a.value("relief");
        m.organization = std::max(0, m.organization + a.value("organization"));
        done.push_back("organizzazione al " + std::to_string(m.organization / 10) + "%");
        record(s, m, "concession", "il governo concede", done);
        return {true, ""};
    }
    if (action == "autonomy") {
        for (const std::string& p : m.provinces) s.discontent[p].autonomy = s.today;
        m.organization = std::max(0, m.organization + a.value("organization"));
        record(s, m, "autonomy", "il governo concede l'autonomia", {std::to_string(m.provinces.size()) + " province autonome", "lo Stato resta proprietario"});
        return {true, ""};
    }
    if (action == "negotiate") {
        const int gov = std::max(1, home_men(s, tag));
        const int ratio = static_cast<int>(static_cast<std::int64_t>(rebel_men(s, m)) * 1000 / gov);
        const CivilWar* w = m.civil_war ? &s.civil_wars.at(m.civil_war) : nullptr;
        // ED-3.2B: rebels on the way to victory (outcomes.win_men_ratio held this month) do not settle for less.
        const bool winning = m.strong_months > 0;
        const bool accepted = !winning && (ratio >= a.value("accept_from") || (w && w->status == "stalemate") || m.organization < 400);
        record(s, m, "negotiation", accepted ? "trattativa accettata dai ribelli" : winning ? "i ribelli, vicini alla vittoria, rifiutano la trattativa" : "i ribelli rifiutano la trattativa",
               {"forze ribelli al " + std::to_string(ratio / 10) + "% di quelle dello Stato"});
        if (!accepted) {
            add_legitimacy(s, tag, a.value("legitimacy_refused"));
            m.organization = std::min(1000, m.organization + a.value("organization_refused"));
            return {true, "trattativa rifiutata"};
        }
        // ED-3.2B: a region already autonomous that took up arms again has nothing left to be granted but independence:
        // the agreement founds its state (ED-3.3 requirements); otherwise the compromise is a (reinforced) autonomy.
        bool autonomous = false;
        for (const std::string& p : m.provinces)
            if (const auto d = s.discontent.find(p); d != s.discontent.end() && d->second.autonomy != 0) autonomous = true;
        if (m.kind == "independence" && autonomous && c.states) {
            end_conflict(s, c, id, "rebels", "accordo d'indipendenza dopo l'autonomia");
            return {true, ""};
        }
        end_conflict(s, c, id, "compromise", "compromesso negoziato");
        return {true, ""};
    }
    if (action == "amnesty") {
        m.organization = std::max(0, m.organization + a.value("organization"));
        for (const std::string& p : m.provinces) s.discontent[p].resentment = std::max(0, s.discontent[p].resentment + a.value("resentment"));
        if (m.armed()) {
            settle_armies(s, m, false);
            return_provinces(s, m, "");
            m.stage = "movement";
            m.stage_since = s.today;
            m.relation = "truce";
        }
        record(s, m, "amnesty", "il governo concede l'amnistia", {"organizzazione al " + std::to_string(m.organization / 10) + "%"});
        return {true, ""};
    }
    if (action == "accept_demands") {
        if (m.armed()) {
            end_conflict(s, c, id, "rebels", "il governo accoglie le richieste");
        } else {
            const std::vector<std::string> done = carry_out(s, c, m);
            m.outcome = m.kind == "independence" || m.kind == "feudal" ? "richieste accolte: autonomia ottenuta" : "richieste accolte";
            record(s, m, "concession", "il governo accoglie le richieste", done);
            m.stage = "ended";
            m.ended = s.today;
        }
        return {true, ""};
    }
    (void)money_text;
    return {false, "azione sconosciuta"};
}

// --- the AI of governments: politics ---------------------------------------------------------------------------------

void government_ai(GameState& s, const RebellionContext& c) {
    std::vector<std::pair<std::string, std::uint64_t>> todo;
    for (const auto& [id, m] : s.movements)
        if (m.active() && m.state != s.player) todo.push_back({m.state, id});
    for (const auto& [tag, id] : todo) {
        if (!s.movements.count(id) || !s.movements.at(id).active()) continue;
        const RebelMovement& m = s.movements.at(id);
        const auto actions = rebel_actions(s, c, tag, id);
        const auto can = [&](const char* a) {
            for (const RebelAction& x : actions)
                if (x.id == a) return x.enabled;
            return false;
        };
        std::string choice;
        if (m.armed()) {
            // In arms: talk only when the war has stalled, or when the rebels have stood as strong as the state through
            // months of fighting (never in the month they rise: the state tries its armies first).
            const CivilWar* w = m.civil_war ? &s.civil_wars.at(m.civil_war) : nullptr;
            const int ratio = static_cast<int>(static_cast<std::int64_t>(rebel_men(s, m)) * 1000 / std::max(1, home_men(s, tag)));
            const int fighting = months_between(m.stage_since, s.today);
            // ED-3.2B: no offer the rebels on the way to victory would refuse; to a region already autonomous a settlement
            // means independence, offered only in a stalemate or when the rebels stand at least as strong as the state.
            bool autonomous = false;
            for (const std::string& p : m.provinces)
                if (const auto d = s.discontent.find(p); d != s.discontent.end() && d->second.autonomy != 0) autonomous = true;
            // ED-3.8: a government fighting for its survival abroad, or rebuilding, cannot hold two fronts: it talks sooner.
            const int needed = m.kind == "independence" && autonomous ? 1000 : goal_negotiate_ratio(s, tag, 800);
            if (can("negotiate") && m.strong_months == 0 && ((w && w->status == "stalemate") || (ratio >= needed && fighting >= 3))) choice = "negotiate";
        } else if (m.organization >= 400) {
            const int legitimacy = s.polities.count(tag) ? s.polities.at(tag).legitimacy : 500;
            if (m.kind == "popular" && can("concede")) choice = "concede";
            else if ((m.kind == "feudal" || m.kind == "independence") && m.support >= 600 && can("autonomy")) choice = "autonomy";
            else if (can("repress") && legitimacy >= 400 && force_ratio(s, m) >= 1000) choice = "repress";
            else if (can("arrest")) choice = "arrest";
            else if (m.kind == "feudal" && can("concede")) choice = "concede";
        }
        if (!choice.empty()) {
            (void)rebel_action(s, c, tag, id, choice);
            ++s.ai_diagnostics["rebellion:ai_" + choice];
        }
    }
}

// --- orders of the armies -----------------------------------------------------------------------------------------------

namespace {

// Breadth-first from a province over what `passable` allows, up to `depth` steps: province -> steps.
std::map<std::string, int> reach(const RebellionContext& c, const std::string& from, int depth, const std::function<bool(const std::string&)>& passable) {
    std::map<std::string, int> out;
    if (!c.graph) return out;
    std::deque<std::string> queue{from};
    out[from] = 0;
    while (!queue.empty()) {
        const std::string p = queue.front();
        queue.pop_front();
        const int d = out.at(p);
        if (d >= depth) continue;
        for (const std::string& n : neighbours_of(c, p))
            if (!out.count(n) && passable(n)) {
                out[n] = d + 1;
                queue.push_back(n);
            }
    }
    return out;
}

bool idle(const GameState& s, const MilitaryRules& m, const Army& a) {
    return a.battle == 0 && !a.retreating && !a.moving() && !a.regiments.empty() && !in_forced_return(s, m, a);
}

void order(GameState& s, const RebellionContext& c, std::uint64_t army, const std::string& to, const char* why) {
    if (to.empty() || s.armies.at(army).province == to) return;
    if (order_move(s, *c.military, *c.graph, army, to, false).ok) ++s.ai_diagnostics[std::string("rebellion:orders_") + why];
}

}  // namespace

void rebel_orders(GameState& s, const RebellionContext& c) {
    if (!c.military || !c.graph) return;
    bool any = false;
    for (const auto& [id, m] : s.movements) any = any || m.armed();
    if (!any) return;
    const MilitaryRules& mr = *c.military;
    for (auto& [mid, m] : s.movements) {
        if (!m.armed()) continue;
        const std::string side = m.side(), tag = m.state;
        const world::Nation* nation = s.campaign.nation(tag);
        const std::string capital = nation ? nation->capital : std::string();
        const bool stalemate = m.civil_war != 0 && s.civil_wars.count(m.civil_war) && s.civil_wars.at(m.civil_war).status == "stalemate";
        const auto passable_rebels = [&](const std::string& p) {
            const world::ProvinceState* ps = s.campaign.state(p);
            return ps && (holder(*ps) == side || holder(*ps) == tag);
        };
        // 1. The rebels: an army of the state they can beat nearby, else a province of theirs still held by the state,
        //    the capital in a civil war when they are strong enough. In a stalemate they hold what they have.
        std::vector<std::uint64_t> rebels, government;
        for (const auto& [aid, a] : s.armies) {
            if (a.owner == side && idle(s, mr, a)) rebels.push_back(aid);
            if (a.owner == tag && tag != s.player && idle(s, mr, a)) government.push_back(aid);
        }
        std::set<std::string> movement_provinces(m.provinces.begin(), m.provinces.end());
        for (const std::uint64_t aid : rebels) {
            if (stalemate) break;
            const Army& a = s.armies.at(aid);
            const std::int64_t power = army_power(s, mr, a, false);
            const auto near = reach(c, a.province, 6, passable_rebels);
            std::string target;
            int best = 1000;
            for (const auto& [oid, o] : s.armies) {
                if (o.owner != tag || o.regiments.empty() || o.retreating) continue;
                const auto d = near.find(o.province);
                if (d == near.end() || d->second > 3) continue;
                if (army_power(s, mr, o, true) * 1000 > power * 800) continue;  // only a fight it should win
                if (d->second < best) {
                    best = d->second;
                    target = o.province;
                }
            }
            if (target.empty() && m.stage == "civil_war" && !capital.empty() && near.count(capital) && near.at(capital) <= 6) {
                const world::ProvinceState* cp = s.campaign.state(capital);
                if (cp && holder(*cp) == tag && a.men() >= 2 * garrison_of(s, mr, capital)) target = capital;
            }
            if (target.empty()) {
                best = 1000;
                for (const auto& [p, d] : near) {
                    const world::ProvinceState* ps = s.campaign.state(p);
                    if (!ps || holder(*ps) != tag || !movement_provinces.count(p)) continue;
                    if (d < best || (d == best && p < target)) {
                        best = d;
                        target = p;
                    }
                }
            }
            order(s, c, aid, target, "rebels");
        }
        // 2. The state (the AI's): a guard at the capital, then at most two armies on each rebel army, nearest first, until
        //    they outweigh it; the others retake the provinces the rebels hold. Never every army on one province.
        if (government.empty()) continue;
        const auto passable_state = [&](const std::string& p) {
            const world::ProvinceState* ps = s.campaign.state(p);
            return ps && (holder(*ps) == tag || holder(*ps) == side || ps->owner == tag);
        };
        std::uint64_t guard = 0;
        int guard_distance = 1000;
        if (!capital.empty()) {
            for (const auto& [aid, a] : s.armies)
                if (a.owner == tag && a.province == capital && !a.regiments.empty()) guard = aid;
            if (guard == 0)
                for (const std::uint64_t aid : government) {
                    const auto r = reach(c, s.armies.at(aid).province, 12, passable_state);
                    if (const auto d = r.find(capital); d != r.end() && d->second < guard_distance) {
                        guard_distance = d->second;
                        guard = aid;
                    }
                }
        }
        if (guard != 0 && s.armies.count(guard) && s.armies.at(guard).province != capital && idle(s, mr, s.armies.at(guard))) order(s, c, guard, capital, "guard");
        std::map<std::string, int> assigned_count;
        std::map<std::string, std::int64_t> assigned_power;
        for (const std::uint64_t aid : government) {
            if (aid == guard || !s.armies.count(aid)) continue;
            const Army& a = s.armies.at(aid);
            const auto near = reach(c, a.province, 10, passable_state);
            std::string target;
            int best = 1000;
            for (const auto& [rid, r] : s.armies) {
                if (r.owner != side || r.regiments.empty()) continue;
                const auto d = near.find(r.province);
                if (d == near.end()) continue;
                const std::int64_t need = army_power(s, mr, r, true) * 13 / 10;
                if (assigned_count[r.province] >= 2 || assigned_power[r.province] >= need) continue;
                if (d->second < best) {
                    best = d->second;
                    target = r.province;
                }
            }
            if (target.empty()) {
                for (const auto& [p, d] : near) {
                    const world::ProvinceState* ps = s.campaign.state(p);
                    if (!ps || ps->controller != side || assigned_count[p] >= 2) continue;
                    if (d < best || (d == best && p < target)) {
                        best = d;
                        target = p;
                    }
                }
            }
            if (target.empty()) continue;
            ++assigned_count[target];
            assigned_power[target] += army_power(s, mr, a, false);
            order(s, c, aid, target, "state");
        }
    }
}

namespace {

// The AI of a state facing a revolt in arms raises regiments while it can pay for them (never beyond what its accounts carry).
void government_recruitment(GameState& s, const RebellionContext& c) {
    if (!c.economy || !c.military) return;
    std::set<std::string> threatened;
    for (const auto& [id, m] : s.movements)
        if (m.armed() && m.state != s.player && static_cast<std::int64_t>(rebel_men(s, m)) * 1000 > static_cast<std::int64_t>(state_men(s, m.state)) * 600) threatened.insert(m.state);
    for (const std::string& tag : threatened) {
        const auto* infantry = c.economy->unit("infantry");
        const std::string ground = home_province(s, tag);
        if (!infantry || ground.empty() || !s.countries.count(tag)) continue;
        if (regiments_of(s, tag) + regiments_in_training(s, tag) >= regiment_limit(s, *c.economy, tag)) continue;
        const Ledger l = forecast(s, *c.economy, tag);
        if (l.balance() - infantry->upkeep_monthly < 0 || treasury_account(s, tag) < infantry->recruit * 2) continue;
        if (recruit(s, *c.economy, *c.military, tag, ground, "infantry", nullptr, false).ok) ++s.ai_diagnostics["rebellion:ai_recruit"];
    }
}

}  // namespace

// --- the hooks of sim/military --------------------------------------------------------------------------------------

void note_rebel_battle(GameState& s, const Battle& b, bool attacker_won) {
    const RebelMovement* m = movement_of_side(s, b.attacker);
    const bool rebels_attacked = m != nullptr;
    if (!m) m = movement_of_side(s, b.defender);
    if (!m) return;
    const int rebel_losses = rebels_attacked ? b.attacker_losses : b.defender_losses;
    const int gov_losses = rebels_attacked ? b.defender_losses : b.attacker_losses;
    if (m->civil_war != 0)
        if (auto w = s.civil_wars.find(m->civil_war); w != s.civil_wars.end()) {
            w->second.rebel_losses += rebel_losses;
            w->second.government_losses += gov_losses;
            w->second.last_change = s.today;
        }
    if (rebel_losses + gov_losses < 1000) return;  // outcomes.relevant_battle_men: a skirmish is not an event
    const bool rebels_won = rebels_attacked == attacker_won;
    record(s, *m, "rebel_battle", "battaglia di " + province_label(b.province) + ": " + (rebels_won ? "vincono i ribelli" : "vince lo Stato"),
           {"perdite dei ribelli " + std::to_string(rebel_losses), "perdite dello Stato " + std::to_string(gov_losses)}, b.province);
}

void note_rebel_control(GameState& s, const std::string& province, const std::string& before, const std::string& after) {
    const RebelMovement* taken = movement_of_side(s, after);
    const RebelMovement* lost = movement_of_side(s, before);
    const RebelMovement* m = taken ? taken : lost;
    if (!m) return;
    if (m->civil_war != 0)
        if (auto w = s.civil_wars.find(m->civil_war); w != s.civil_wars.end()) w->second.last_change = s.today;
    if (taken) record(s, *m, "province_taken", "i ribelli prendono " + province_label(province), {"il proprietario resta " + state_name(s, m->state)}, province);
    else record(s, *m, "province_retaken", "lo Stato riprende " + province_label(province), {}, province);
}

// --- install ---------------------------------------------------------------------------------------------------------

void install_rebellion(Simulation& simulation, const RebellionRules& rules, const MilitaryRules* military, std::shared_ptr<const MovementGraph> graph,
                       const EconomyRules* economy, const PoliticsRules* politics, std::shared_ptr<const DynastyRules> dynasty,
                       std::shared_ptr<const StatehoodRules> statehood, const StateRules* states) {
    struct Held {
        RebellionRules rules;
        std::optional<MilitaryRules> military;
        std::shared_ptr<const MovementGraph> graph;
        std::optional<EconomyRules> economy;
        std::optional<PoliticsRules> politics;
        std::shared_ptr<const DynastyRules> dynasty;
        std::shared_ptr<const StatehoodRules> statehood;
        std::optional<StateRules> states;
        [[nodiscard]] RebellionContext context() const {
            return {&rules, military ? &*military : nullptr, graph.get(), economy ? &*economy : nullptr, politics ? &*politics : nullptr, dynasty.get(), statehood.get(),
                    states ? &*states : nullptr};
        }
    };
    auto held = std::make_shared<Held>();
    held->rules = rules;
    if (military) held->military = *military;
    held->graph = std::move(graph);
    if (economy) held->economy = *economy;
    if (politics) held->politics = *politics;
    held->dynasty = std::move(dynasty);
    held->statehood = std::move(statehood);
    if (states) held->states = *states;
    simulation.add_system("rebellion", Phase::Monthly, [held](GameState& s, Rng&) {
        if (s.months_run % static_cast<std::uint64_t>(held->rules.update_months) != 0) return;
        const RebellionContext c = held->context();
        update_discontent(s, c);
        // The map hatches the areas of the movements: redrawn when one of them changes this month.
        std::vector<std::pair<std::uint64_t, std::vector<std::string>>> before;
        for (const auto& [id, m] : s.movements)
            if (m.active()) before.push_back({id, m.provinces});
        update_movements(s, c);
        government_ai(s, c);
        std::vector<std::pair<std::uint64_t, std::vector<std::string>>> after;
        for (const auto& [id, m] : s.movements)
            if (m.active()) after.push_back({id, m.provinces});
        if (before != after) s.changes.owners = true;
        government_recruitment(s, c);
        rebel_orders(s, c);
    });
    simulation.add_system("rebel_orders", Phase::Daily, [held](GameState& s, Rng&) {
        if (s.date().day % 5 != 0) return;
        rebel_orders(s, held->context());
    });
}

}  // namespace aeternum::sim

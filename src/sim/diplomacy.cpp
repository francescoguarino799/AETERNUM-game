#include "sim/diplomacy.hpp"

#include "sim/strategy.hpp"
#include "sim/state_formation.hpp"
#include "sim/treaties.hpp"
#include "sim/succession.hpp"
#include "sim/war_goals.hpp"
#include "sim/war_peace.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <map>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/numbers.hpp"
#include "sim/currency.hpp"
#include "sim/random.hpp"

namespace aeternum::sim {

using json = nlohmann::json;

namespace {

std::int64_t milli(double v) { return scaled_rule_value(v, 1000.0); }

std::string key(const std::string& from, const std::string& to) { return from + ">" + to; }

std::string name_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

void log_as(GameState& s, const std::string& subject, const std::string& kind, const std::string& text, bool record) {
    if (record) s.log.push_back({s.today, kind, subject, text});
}

bool between(const world::Relation& r, const std::string& a, const std::string& b) { return (r.a == a && r.b == b) || (r.a == b && r.b == a); }

bool shares(const std::vector<std::string>& x, const std::vector<std::string>& y) {
    for (const std::string& v : x)
        if (std::find(y.begin(), y.end(), v) != y.end()) return true;
    return false;
}

// The day a relation began: an exact date, or 1 January of its year; otherwise the start.
int since_day(const GameState& s, const std::string& since) {
    if (const auto d = parse_date(since)) return to_serial(*d);
    if (since.size() >= 4 && std::all_of(since.begin(), since.begin() + 4, [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }))
        return to_serial(Date{std::stoi(since.substr(0, 4)), 1, 1});
    return s.start_day;
}

int add_months(const GameState& s, int months) {
    Date d = s.date();
    const int m = d.month - 1 + months;
    d.year += m / 12;
    d.month = m % 12 + 1;
    d.day = std::min(d.day, days_in_month(d.year, d.month));
    return to_serial(d);
}

int men_of(const GameState& s, const std::string& tag) {
    int men = 0;
    for (const auto& [id, a] : s.armies)
        if (a.owner == tag) men += a.men();
    return men;
}

int development_of(const GameState& s, const std::string& id) {
    const auto e = s.provinces.find(id);
    return e == s.provinces.end() ? 1 : std::max(1, e->second.development);
}

bool alive(const GameState& s, const std::string& tag) { return provinces_held(s, tag) > 0; }

// The ruler's traits, or nothing without courts.
TraitEffects effects(const GameState& s, const DiplomacyRules& r, const std::string& tag) { return r.dynasty ? ruler_effects(s, *r.dynasty, tag) : TraitEffects{}; }

// A structured record of the pair's history (the journal keeps the narrative).
void remember(GameState& s, const std::string& kind, const std::string& a, const std::string& b, const std::string& text, bool record) {
    if (record) s.diplomatic_history.push_back({s.today, kind, a, b, text});
}

bool monarchy(const GameState& s, const std::string& tag) {
    const auto c = s.courts.find(tag);
    return c != s.courts.end() && c->second.law != "elective" && c->second.ruler != 0;
}

// The kind of tie, as the opinion breakdown names it.
std::string relation_word(const std::string& type) {
    static const std::map<std::string, std::string> words = {
        {"alliance", "alleanza"},          {"personal_union", "unione personale"}, {"dynastic", "legame dinastico"},
        {"appanage", "appannaggio"},        {"vassal", "vassallaggio"},            {"confederation_member", "confederazione"},
        {"tributary", "tributo"},           {"imperial_estate", "Impero"},          {"nominal_suzerainty", "sovranità nominale"},
        {"dominance", "dominio"},           {"ritual_war", "guerre rituali"},       {"rivalry", "rivalità"},
        {"war", "in guerra"},               {"civil_war", "guerra civile"}};
    const auto it = words.find(type);
    return it == words.end() ? type : it->second;
}

}  // namespace

std::optional<DiplomacyRules> load_diplomacy_rules(const std::filesystem::path& path, geo::IssueLog& log) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        log.error("diplomacy.missing", path.generic_string() + ": not found");
        return std::nullopt;
    }
    const json j = json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        log.error("diplomacy.json", path.generic_string() + ": not a JSON object");
        return std::nullopt;
    }
    DiplomacyRules r;
    try {
        const json& o = j.at("opinion");
        for (const auto& [type, v] : o.at("relations").items()) r.relation_opinion[type] = v.get<int>();
        r.shared_religion = o.at("shared_religion").get<int>();
        r.different_religion = o.at("different_religion").get<int>();
        r.shared_culture = o.at("shared_culture").get<int>();
        r.border = o.at("border").get<int>();
        r.opinion_min = o.at("min").get<int>();
        r.opinion_max = o.at("max").get<int>();
        r.decay_monthly = o.at("decay_monthly").get<int>();
        const json& w = j.at("war");
        r.declaration_stability = milli(w.at("declaration_stability").get<double>());
        r.declaration_opinion = w.at("declaration_opinion").get<int>();
        r.defensive_allies = w.at("defensive_allies").get<bool>();
        r.truce_months = w.at("truce_months").get<int>();
        const json& p = j.at("peace");
        r.peace_accept_below_score = p.at("accept_below_score").get<int>();
        r.exhaustion_months = p.at("exhaustion_months").get<int>();
        const json& a = j.at("alliance");
        r.alliance_max = a.at("max").get<int>();
        r.alliance_accept_opinion = a.at("accept_opinion").get<int>();
        r.alliance_break_opinion = a.at("break_opinion").get<int>();
        const json& g = j.at("gift");
        r.gift_cost = milli(g.at("cost").get<double>());
        r.gift_opinion = g.at("opinion").get<int>();
        r.gift_cap = g.at("cap").get<int>();
        const json& ai = j.at("ai");
        r.ai_every_months = ai.at("evaluate_every_months").get<int>();
        r.ai_war_max_opinion = ai.at("war_max_opinion").get<int>();
        r.ai_independence_max_opinion = ai.value("independence_max_opinion", r.ai_independence_max_opinion);
        r.ai_war_min_treasury = milli(ai.at("war_min_treasury").get<double>());
        r.ai_war_strength_permille = milli(ai.at("war_strength_ratio").get<double>());
        r.ai_war_chance = ai.at("war_chance").get<int>();
        if (ai.contains("internal_politics")) {
            const json& ip = ai.at("internal_politics");
            r.crisis_weakness = ip.at("crisis_weakness").get<std::vector<int>>();
            r.civil_war_weakness = ip.at("civil_war_weakness").get<int>();
            r.war_max_own_crisis = ip.at("war_max_own_crisis").get<int>();
            if (r.crisis_weakness.size() != 4) throw std::runtime_error("ai.internal_politics.crisis_weakness vuole 4 valori (livelli 0-3)");
        }
        r.ai_alliance_min_opinion = ai.at("alliance_min_opinion").get<int>();
        r.ai_alliance_chance = ai.at("alliance_chance").get<int>();
        r.ai_peace_after_months = ai.at("peace_after_months").get<int>();
        r.ai_peace_losing_score = ai.at("peace_losing_score").get<int>();
        r.ai_pact_chance = ai.at("pact_chance").get<int>();
        r.ai_marriage_chance = ai.at("marriage_chance").get<int>();
        r.ai_player_offer_chance = ai.at("player_offer_chance").get<int>();
        const json& pact = j.at("pact");
        r.pact_months = pact.at("durations").get<std::vector<int>>();
        r.pact_opinion = pact.at("opinion").get<int>();
        r.pact_accept_opinion = pact.at("accept_opinion").get<int>();
        r.pact_max = pact.at("max").get<int>();
        r.marriage_max = j.at("marriage").at("max").get<int>();
        r.pact_break_stability_permille = static_cast<int>(milli(pact.at("break_stability").get<double>()));
        r.marriage_opinion = j.at("marriage").at("opinion").get<int>();
        r.marriage_accept_opinion = j.at("marriage").at("accept_opinion").get<int>();
        r.denounce_opinion = j.at("denounce").at("opinion").get<int>();
        r.proposal_days = j.at("proposals").at("days").get<int>();
        r.decline_opinion = j.at("proposals").at("decline_opinion").get<int>();
        if (j.contains("treaties")) {  // ED-3.6
            const json& t = j.at("treaties");
            TreatyRules& q = r.treaties;
            const json& tr = t.at("trust");
            q.trust_min = tr.at("min").get<int>();
            q.trust_max = tr.at("max").get<int>();
            q.trust_violation = tr.at("violation").get<int>();
            q.trust_broken = tr.at("broken").get<int>();
            q.trust_kept = tr.at("kept").get<int>();
            q.trust_honoured = tr.at("honoured").get<int>();
            q.trust_refused = tr.at("refused").get<int>();
            q.trust_decay_months = tr.at("decay_months").get<int>();
            q.trust_opinion_permille = tr.at("opinion_permille").get<int>();
            q.violation_opinion = t.at("violation_opinion").get<int>();
            q.access_months = t.at("access").at("durations").get<std::vector<int>>();
            q.access_accept_opinion = t.at("access").at("accept_opinion").get<int>();
            q.recognition_accept_opinion = t.at("recognition_accept_opinion").get<int>();
            const json& gu = t.at("guarantee");
            q.guarantee_months = gu.at("months").get<int>();
            q.guarantee_max = gu.at("max").get<int>();
            q.guarantee_accept_opinion = gu.at("accept_opinion").get<int>();
            q.guarantee_honour_permille = gu.at("honour_permille").get<int>();
            const json& cl = t.at("claims");
            q.claim_cession_years = cl.at("cession_years").get<int>();
            q.claim_restoration_years = cl.at("restoration_years").get<int>();
            q.claim_succession_years = cl.at("succession_years").get<int>();
            q.cooldown_refused_months = t.at("cooldowns").at("refused_months").get<int>();
            q.cooldown_broken_months = t.at("cooldowns").at("broken_months").get<int>();
            q.rival_opinion = t.at("rival_opinion").get<int>();
            const json& ta = t.at("ai");
            q.ai_every_months = ta.at("evaluate_every_months").get<int>();
            q.ai_guarantee_chance = ta.at("guarantee_chance").get<int>();
            q.ai_access_chance = ta.at("access_chance").get<int>();
            q.ai_trade_chance = ta.at("trade_chance").get<int>();
            q.ai_guarantee_weak_permille = ta.at("guarantee_weak_permille").get<int>();
            q.ai_guarantee_threat_permille = ta.at("guarantee_threat_permille").get<int>();
            q.ai_break_alliance_opinion = ta.at("break_alliance_opinion").get<int>();
            q.ai_break_alliance_trust = ta.at("break_alliance_trust").get<int>();
            q.ai_alliance_min_years = ta.at("alliance_min_years").get<int>();
            const json& co = t.at("continuity");
            q.demand_adjacent_permille = co.at("demand_adjacent_permille").get<int>();
            q.demand_enclave_permille = co.at("demand_enclave_permille").get<int>();
            q.cost_core_permille = co.at("cost_core_permille").get<int>();
            q.cost_exclave_permille = co.at("cost_exclave_permille").get<int>();
            q.alliance_exclave_bonus = co.at("alliance_exclave_bonus").get<int>();
            q.guarantee_enclave_bonus = co.at("guarantee_enclave_bonus").get<int>();
            if (q.trust_min >= q.trust_max || q.ai_every_months < 1 || q.trust_decay_months < 1 || q.access_months.empty() || q.cost_exclave_permille >= 1000)
                throw std::runtime_error("treaties: trust min < max, evaluate_every_months >= 1, decay_months >= 1, a duration of access, cost_exclave_permille < 1000");
        }
    } catch (const std::exception& ex) {
        log.error("diplomacy.field", path.generic_string() + ": " + ex.what());
        return std::nullopt;
    }
    if (r.opinion_min >= r.opinion_max || r.ai_every_months < 1 || r.truce_months < 0 || r.alliance_max < 0 || r.gift_cost < 0) {
        log.error("diplomacy.values", path.generic_string() + ": opinion min < max, evaluate_every_months >= 1, non-negative truce, alliances and gift cost");
        return std::nullopt;
    }
    return r;
}

// --- opinion ------------------------------------------------------------------------------

bool borders(const GameState& s, const MovementGraph& g, const std::string& a, const std::string& b) {
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != a) continue;
        const int v = g.index(id);
        if (v < 0) continue;
        for (const int n : g.neighbours(v))
            if (const world::ProvinceState* q = s.campaign.state(g.id(n)); q && q->owner == b) return true;
    }
    return false;
}

std::vector<std::string> neighbours_of(const GameState& s, const MovementGraph& g, const std::string& tag) {
    std::set<std::string> out;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != tag) continue;
        const int v = g.index(id);
        if (v < 0) continue;
        for (const int n : g.neighbours(v))
            if (const world::ProvinceState* q = s.campaign.state(g.id(n)); q && !q->owner.empty() && q->owner != tag) out.insert(q->owner);
    }
    return {out.begin(), out.end()};
}

namespace {

// The opinion with the common border already known (the AI computes all borders once a month).
Opinion opinion_with(const GameState& s, const DiplomacyRules& r, const std::string& from, const std::string& to, bool border) {
    Opinion o;
    const world::Nation* a = s.campaign.nation(from);
    const world::Nation* b = s.campaign.nation(to);
    if (!a || !b || from == to) return o;
    std::set<std::string> counted;
    for (const world::Relation& rel : s.campaign.relations) {
        if (!between(rel, from, to) || !counted.insert(rel.type).second) continue;
        const auto v = r.relation_opinion.find(rel.type);
        if (v != r.relation_opinion.end() && v->second != 0) o.parts.push_back({relation_word(rel.type), v->second});
    }
    if (!a->religions.empty() && !b->religions.empty()) {
        if (shares(a->religions, b->religions)) o.parts.push_back({"stessa religione", r.shared_religion});
        else o.parts.push_back({"religione diversa", r.different_religion});
    }
    if (!a->cultures.empty() && shares(a->cultures, b->cultures)) o.parts.push_back({"stessa cultura", r.shared_culture});
    if (border) o.parts.push_back({"confine comune", r.border});
    for (const Treaty& t : s.treaties) {
        if (!((t.a == from && t.b == to) || (t.a == to && t.b == from)) || (t.until != 0 && t.until <= s.today)) continue;
        if (t.type == "non_aggression") o.parts.push_back({"patto di non aggressione", r.pact_opinion});
        if (t.type == "royal_marriage") o.parts.push_back({"matrimonio dinastico", r.marriage_opinion});
    }
    if (const auto e = s.opinion_events.find(key(from, to)); e != s.opinion_events.end() && e->second != 0)
        o.parts.push_back({"fatti della partita", e->second});
    // ED-3.6: how far it trusts the other's word (sim/treaties.hpp).
    if (const int t = trust(s, from, to) * r.treaties.trust_opinion_permille / 1000; t != 0) o.parts.push_back({"fiducia", t});
    // ED-3.8: what it remembers of the other (wars fought, provinces lost, wars fought side by side; sim/strategy.hpp).
    if (const int m = memory_opinion(s, from, to); m != 0) o.parts.push_back({"memoria storica", m});
    for (const OpinionPart& p : o.parts) o.total += p.value;
    o.total = std::clamp(o.total, r.opinion_min, r.opinion_max);
    std::stable_sort(o.parts.begin(), o.parts.end(), [](const OpinionPart& x, const OpinionPart& y) { return std::abs(x.value) > std::abs(y.value); });
    return o;
}

}  // namespace

Opinion opinion(const GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& from, const std::string& to) {
    return opinion_with(s, r, from, to, g != nullptr && borders(s, *g, from, to));
}

void change_opinion(GameState& s, const DiplomacyRules& r, const std::string& from, const std::string& to, int points, int cap) {
    int& v = s.opinion_events[key(from, to)];
    v += points;
    if (cap > 0) v = std::min(v, cap);
    v = std::clamp(v, r.opinion_min, r.opinion_max);
    if (v == 0) s.opinion_events.erase(key(from, to));
}

// --- relations ----------------------------------------------------------------------------

bool allied(const GameState& s, const std::string& a, const std::string& b) {
    return std::any_of(s.campaign.relations.begin(), s.campaign.relations.end(),
                       [&](const world::Relation& r) { return r.type == "alliance" && between(r, a, b); });
}

std::vector<std::string> allies_of(const GameState& s, const std::string& tag) {
    std::set<std::string> out;
    for (const world::Relation& r : s.campaign.relations) {
        if (r.type != "alliance") continue;
        if (r.a == tag) out.insert(r.b);
        if (r.b == tag) out.insert(r.a);
    }
    out.erase(tag);
    return {out.begin(), out.end()};
}

const Truce* truce_between(const GameState& s, const std::string& a, const std::string& b) {
    for (const Truce& t : s.truces)
        if (t.until > s.today && ((t.a == a && t.b == b) || (t.a == b && t.b == a))) return &t;
    return nullptr;
}

int war_score(const GameState& s, const std::string& a, const std::string& b) {
    long long dev_a = 0, dev_b = 0, held_by_a = 0, held_by_b = 0;
    for (const auto& [id, p] : s.campaign.provinces) {
        const int d = development_of(s, id);
        if (p.owner == a) {
            dev_a += d;
            if (p.controller == b) held_by_b += d;
        } else if (p.owner == b) {
            dev_b += d;
            if (p.controller == a) held_by_a += d;
        }
    }
    if (dev_a == 0 || dev_b == 0) return 0;
    const double score = 100.0 * static_cast<double>(held_by_a) / static_cast<double>(dev_b) - 100.0 * static_cast<double>(held_by_b) / static_cast<double>(dev_a);
    return std::clamp(static_cast<int>(std::lround(score)), -100, 100);
}

int war_months(const GameState& s, const std::string& a, const std::string& b) {
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == "war" && between(r, a, b)) return std::max(0, (s.today - since_day(s, r.since)) * 12 / 365);
    return 0;
}

// --- actions ------------------------------------------------------------------------------

ActionResult can_propose_alliance(const GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& from, const std::string& to) {
    if (from.empty() || to.empty() || from == to) return {false, "serve un altro Stato"};
    if (!s.campaign.nation(to) || !alive(s, from) || !alive(s, to)) return {false, "entrambi gli Stati devono avere province"};
    if (!recognizes(s, from, to) || !recognizes(s, to, from)) return {false, "uno dei due Stati non riconosce l'altro"};  // ED-3.3
    if (allied(s, from, to)) return {false, "già alleati"};
    if (at_war(s, from, to)) return {false, "i due Stati sono in guerra"};
    if (cooling(s, "alliance", from, to) || cooling(s, "alliance", to, from)) return {false, "un'alleanza tra i due è stata rotta da poco"};  // ED-3.6
    if (static_cast<int>(allies_of(s, from).size()) >= r.alliance_max) return {false, "già " + std::to_string(r.alliance_max) + " alleanze: il massimo"};
    if (static_cast<int>(allies_of(s, to).size()) >= r.alliance_max) return {false, name_of(s, to) + " ha già il massimo di alleanze"};
    if (to == s.player) return {false, "lo Stato del giocatore risponde da sé (proposta nel suo pannello)"};
    const int o = opinion(s, r, g, to, from).total;
    const int need = r.alliance_accept_opinion + effects(s, r, to).alliance_opinion;
    if (o < need) return {false, name_of(s, to) + " rifiuta: la sua opinione è " + std::to_string(o) + ", servono " + std::to_string(need)};
    return {true, {}};
}

ActionResult propose_alliance(GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& from, const std::string& to, bool record) {
    if (auto check = can_propose_alliance(s, r, g, from, to); !check.ok) return check;
    form_alliance(s, from, to, "stretta durante la partita");  // ED-3.6: the relation and its treaty
    log_as(s, from, "alliance", name_of(s, from) + " e " + name_of(s, to) + " stringono un'alleanza", record);
    remember(s, "alliance", from, to, "alleanza stretta", record);
    return {true, {}};
}

ActionResult can_break_alliance(const GameState& s, const std::string& from, const std::string& to) {
    if (!allied(s, from, to)) return {false, "non sono alleati"};
    return {true, {}};
}

ActionResult break_alliance(GameState& s, const DiplomacyRules& r, const std::string& from, const std::string& to, bool record) {
    if (auto check = can_break_alliance(s, from, to); !check.ok) return check;
    // ED-3.6: leaving an ally in the middle of a war is a violation of the alliance; otherwise it ends, terminated.
    const auto ally_enemies = enemies_of(s, to);
    if (!ally_enemies.empty()) {
        if (const Treaty* t = treaty_in_force(s, "alliance", from, to))
            (void)record_violation(s, r, t->id, "mutual_defence", from, to, "alleanza rotta mentre l'alleato è in guerra con " + name_of(s, ally_enemies.front()));
    }
    (void)end_alliance(s, from, to, "terminated", "rotta da " + name_of(s, from));
    change_trust(s, r.treaties, to, from, r.treaties.trust_broken);
    start_cooldown(s, "alliance", from, to, r.treaties.cooldown_broken_months);
    change_opinion(s, r, to, from, r.alliance_break_opinion + effects(s, r, to).betrayal);  // a loyal ruler does not forget
    s.changes.owners = true;
    log_as(s, from, "alliance_broken", name_of(s, from) + " rompe l'alleanza con " + name_of(s, to), record);
    remember(s, "alliance_broken", from, to, name_of(s, from) + " rompe l'alleanza", record);
    return {true, {}};
}

ActionResult can_send_gift(const GameState& s, const DiplomacyRules& r, const std::string& from, const std::string& to) {
    if (from.empty() || to.empty() || from == to || !s.campaign.nation(to)) return {false, "serve un altro Stato"};
    const auto c = s.countries.find(from);
    if (c == s.countries.end()) return {false, "nessun tesoro"};
    if (at_war(s, from, to)) return {false, "i due Stati sono in guerra"};
    if (const Money price = to_national(s, from, r.gift_cost); c->second.treasury < price)
        return {false, "servono " + format_national(s, from, price) + ", il tesoro ne ha " + format_national(s, from, c->second.treasury)};
    if (const auto e = s.opinion_events.find(key(to, from)); e != s.opinion_events.end() && e->second >= r.gift_cap)
        return {false, "i doni hanno già dato tutto il loro effetto (" + std::to_string(r.gift_cap) + ")"};
    return {true, {}};
}

ActionResult send_gift(GameState& s, const DiplomacyRules& r, const std::string& from, const std::string& to, bool record) {
    if (auto check = can_send_gift(s, r, from, to); !check.ok) return check;
    const Money price = to_national(s, from, r.gift_cost);  // the donor pays in its currency
    s.countries.at(from).treasury -= price;
    trace_treasury(s, s.countries.at(from), "gift", -price);
    change_opinion(s, r, to, from, r.gift_opinion, r.gift_cap);
    log_as(s, from, "gift", "dono di " + format_national(s, from, price) + " a " + name_of(s, to) + ": la sua opinione migliora di " + std::to_string(r.gift_opinion),
           record);
    remember(s, "gift", from, to, "dono di " + format_money(r.gift_cost) + " ducati", record);
    return {true, {}};
}

ActionResult declare_war_on(GameState& s, const DiplomacyRules& r, const MilitaryRules& m, const std::string& from, const std::string& to, bool record) {
    if (auto res = declare_war(s, m, from, to, record); !res.ok) return res;
    // Stability: the monthly accounts keep it within the economy's bounds (economy.json).
    if (auto c = s.countries.find(from); c != s.countries.end()) c->second.stability += r.declaration_stability;
    change_opinion(s, r, to, from, r.declaration_opinion);
    log_as(s, to, "war_declared_on", name_of(s, from) + " dichiara guerra a " + name_of(s, to), record);
    remember(s, "war", from, to, name_of(s, from) + " dichiara guerra", record);
    // A war ends a royal marriage between the two (a pact would have forbidden the war).
    if (treaty_between(s, "royal_marriage", from, to)) {
        if (const Treaty* t = treaty_in_force(s, "royal_marriage", from, to)) (void)end_treaty(s, t->id, "terminated", "sciolto dalla guerra");  // ED-3.6
        log_as(s, from, "marriage_ended", "la guerra scioglie il matrimonio dinastico tra " + name_of(s, from) + " e " + name_of(s, to), record);
        remember(s, "marriage_ended", from, to, "matrimonio sciolto dalla guerra", record);
    }
    if (!r.defensive_allies) return {true, {}};
    const std::string date = format_iso(s.date());
    std::vector<std::string> defenders = allies_of(s, to);
    // E4.5.1: a crown in personal union follows its senior into a defensive war.
    for (const CrownUnion& u : s.crown_unions)
        if (u.senior == to && u.kind == "personal" && std::find(defenders.begin(), defenders.end(), u.junior) == defenders.end()) defenders.push_back(u.junior);
    for (const std::string& ally : defenders) {
        if (ally == from) continue;
        if (allied(s, ally, from) || !can_declare_war(s, m, ally, from).ok) {
            // ED-3.6: an ally prevented (bound to the attacker too, a truce, a pact) is recorded, not a violation.
            if (!at_war(s, ally, from)) remember(s, "ally_prevented", ally, to, name_of(s, ally) + " non può entrare in guerra contro " + name_of(s, from), record);
            continue;
        }
        change_trust(s, r.treaties, to, ally, r.treaties.trust_honoured);  // ED-3.6: an obligation honoured
        open_war_record(s, m, ally, from, "defend_ally", to);  // E4.5
        s.campaign.relations.push_back({"war", ally, from, date, "game", "", "in difesa di " + name_of(s, to)});
        change_opinion(s, r, ally, from, r.declaration_opinion / 2);
        log_as(s, ally, "ally_joins", name_of(s, ally) + " entra in guerra contro " + name_of(s, from) + " in difesa di " + name_of(s, to), record);
        remember(s, "war", ally, from, name_of(s, ally) + " entra in guerra in difesa di " + name_of(s, to), record);
        if (!s.player.empty() && from == s.player) log_as(s, from, "war_declared_on", name_of(s, ally) + " entra in guerra contro di noi", record);
    }
    (void)honour_guarantees(s, r, m, from, to, record);  // ED-3.6
    return {true, {}};
}

ActionResult accepts_peace(const GameState& s, const DiplomacyRules& r, const std::string& who, const std::string& other) {
    if (!at_war(s, who, other)) return {false, "i due Stati non sono in guerra"};
    if (!s.player.empty() && who == s.player) return {false, "lo Stato del giocatore risponde da sé (proposta nel suo pannello)"};
    const int score = war_score(s, who, other), months = war_months(s, who, other);
    const int below = r.peace_accept_below_score + effects(s, r, who).peace_score;
    if (score < below || months >= r.exhaustion_months) return {true, {}};
    return {false, name_of(s, who) + " rifiuta: è in vantaggio (punteggio " + std::string(score > 0 ? "+" : "") + std::to_string(score) + ", accetta sotto " +
                       std::to_string(below) + " o dopo " + std::to_string(r.exhaustion_months) + " mesi di guerra)"};
}

ActionResult can_propose_peace(const GameState& s, const DiplomacyRules& r, const std::string& from, const std::string& to) {
    if (auto check = can_make_peace(s, from, to); !check.ok) return check;
    return accepts_peace(s, r, to, from);
}

ActionResult propose_peace(GameState& s, const DiplomacyRules& r, const std::string& from, const std::string& to, bool record) {
    if (auto check = can_propose_peace(s, r, from, to); !check.ok) return check;
    if (auto res = make_peace(s, from, to, record); !res.ok) return res;
    (void)make_truce(s, from, to, add_months(s, r.truce_months), {}, "pace bianca");  // ED-3.6
    remember(s, "peace", from, to, "pace bianca, tregua di " + std::to_string(r.truce_months) + " mesi", record);
    return {true, {}};
}

// --- treaties ----------------------------------------------------------------------------

int treaties_of(const GameState& s, const std::string& type, const std::string& tag) {
    int n = 0;
    for (const Treaty& t : s.treaties) n += t.type == type && (t.a == tag || t.b == tag) && (t.until == 0 || t.until > s.today) ? 1 : 0;
    return n;
}

const Treaty* treaty_between(const GameState& s, const std::string& type, const std::string& a, const std::string& b) {
    for (const Treaty& t : s.treaties)
        if (t.type == type && ((t.a == a && t.b == b) || (t.a == b && t.b == a)) && (t.until == 0 || t.until > s.today)) return &t;
    return nullptr;
}

namespace {
ActionResult basic_pair(const GameState& s, const std::string& from, const std::string& to) {
    if (from.empty() || to.empty() || from == to || !s.campaign.nation(to)) return {false, "serve un altro Stato"};
    if (!alive(s, from) || !alive(s, to)) return {false, "entrambi gli Stati devono avere province"};
    if (at_war(s, from, to)) return {false, "i due Stati sono in guerra"};
    // ED-3.3: no treaty with a state one does not recognise (or that does not recognise it).
    if (!recognizes(s, from, to)) return {false, name_of(s, from) + " non riconosce " + name_of(s, to)};
    if (!recognizes(s, to, from)) return {false, name_of(s, to) + " non riconosce " + name_of(s, from)};
    return {true, {}};
}
}  // namespace

ActionResult can_propose_pact(const GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& from, const std::string& to, int months) {
    if (auto b = basic_pair(s, from, to); !b.ok) return b;
    if (std::find(r.pact_months.begin(), r.pact_months.end(), months) == r.pact_months.end()) return {false, "durata non prevista"};
    if (treaty_between(s, "non_aggression", from, to)) return {false, "c'è già un patto di non aggressione"};
    if (treaties_of(s, "non_aggression", from) >= r.pact_max) return {false, "già " + std::to_string(r.pact_max) + " patti: il massimo"};
    if (treaties_of(s, "non_aggression", to) >= r.pact_max) return {false, name_of(s, to) + " ha già il massimo di patti"};
    if (to == s.player) return {false, "lo Stato del giocatore risponde da sé (proposta nel suo pannello)"};
    const int o = opinion(s, r, g, to, from).total, need = r.pact_accept_opinion + effects(s, r, to).pact_opinion;
    if (o < need) return {false, name_of(s, to) + " rifiuta: la sua opinione è " + std::to_string(o) + ", servono " + std::to_string(need)};
    return {true, {}};
}

namespace {
void sign(GameState& s, const std::string& type, const std::string& a, const std::string& b, int until, const std::string& cause) {
    Treaty t;  // ED-3.6: through the registry, with its clauses and cause
    t.type = type;
    t.a = a;
    t.b = b;
    t.until = until;
    t.cause = cause;
    (void)sign_treaty(s, std::move(t));
}
}  // namespace

ActionResult propose_pact(GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& from, const std::string& to, int months, bool record) {
    if (auto c = can_propose_pact(s, r, g, from, to, months); !c.ok) return c;
    sign(s, "non_aggression", from, to, add_months(s, months), "proposto da " + name_of(s, from));
    log_as(s, from, "pact", name_of(s, from) + " e " + name_of(s, to) + " firmano un patto di non aggressione per " + std::to_string(months / 12) + " anni", record);
    remember(s, "pact", from, to, "patto di non aggressione fino al " + format_it(from_serial(add_months(s, months))), record);
    return {true, {}};
}

ActionResult can_break_pact(const GameState& s, const std::string& from, const std::string& to) {
    if (!treaty_between(s, "non_aggression", from, to)) return {false, "nessun patto in vigore"};
    return {true, {}};
}

ActionResult break_pact(GameState& s, const DiplomacyRules& r, const std::string& from, const std::string& to, bool record) {
    if (auto c = can_break_pact(s, from, to); !c.ok) return c;
    if (const Treaty* t = treaty_in_force(s, "non_aggression", from, to)) (void)end_treaty(s, t->id, "terminated", "rotto da " + name_of(s, from));  // ED-3.6
    change_trust(s, r.treaties, to, from, r.treaties.trust_broken);
    if (auto c = s.countries.find(from); c != s.countries.end()) c->second.stability += r.pact_break_stability_permille;
    change_opinion(s, r, to, from, r.alliance_break_opinion + effects(s, r, to).betrayal);
    log_as(s, from, "pact_broken", name_of(s, from) + " rompe il patto di non aggressione con " + name_of(s, to), record);
    remember(s, "pact_broken", from, to, name_of(s, from) + " rompe il patto", record);
    return {true, {}};
}

ActionResult can_propose_marriage(const GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& from, const std::string& to) {
    if (auto b = basic_pair(s, from, to); !b.ok) return b;
    if (!monarchy(s, from) || !monarchy(s, to)) return {false, "servono due monarchie ereditarie"};
    if (treaty_between(s, "royal_marriage", from, to)) return {false, "c'è già un matrimonio tra le due case"};
    if (!heir_of(s, from) || !heir_of(s, to)) return {false, "serve un erede in vita in entrambe le case"};
    if (treaties_of(s, "royal_marriage", from) >= r.marriage_max) return {false, "già " + std::to_string(r.marriage_max) + " matrimoni: il massimo"};
    if (treaties_of(s, "royal_marriage", to) >= r.marriage_max) return {false, name_of(s, to) + " ha già il massimo di matrimoni"};
    if (to == s.player) return {false, "lo Stato del giocatore risponde da sé (proposta nel suo pannello)"};
    const int o = opinion(s, r, g, to, from).total, need = r.marriage_accept_opinion + effects(s, r, to).alliance_opinion;
    if (o < need) return {false, name_of(s, to) + " rifiuta: la sua opinione è " + std::to_string(o) + ", servono " + std::to_string(need)};
    return {true, {}};
}

ActionResult propose_marriage(GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& from, const std::string& to, bool record) {
    if (auto c = can_propose_marriage(s, r, g, from, to); !c.ok) return c;
    sign(s, "royal_marriage", from, to, 0, "proposto da " + name_of(s, from));
    log_as(s, from, "marriage", "matrimonio dinastico tra le case di " + name_of(s, from) + " e di " + name_of(s, to), record);
    remember(s, "marriage", from, to, "matrimonio dinastico", record);
    return {true, {}};
}

ActionResult can_denounce(const GameState& s, const std::string& from, const std::string& to) {
    if (from.empty() || to.empty() || from == to || !s.campaign.nation(to)) return {false, "serve un altro Stato"};
    if (allied(s, from, to)) return {false, "non si denuncia un alleato: prima rompi l'alleanza"};
    return {true, {}};
}

ActionResult denounce(GameState& s, const DiplomacyRules& r, const std::string& from, const std::string& to, bool record) {
    if (auto c = can_denounce(s, from, to); !c.ok) return c;
    change_opinion(s, r, to, from, r.denounce_opinion);
    change_opinion(s, r, from, to, r.denounce_opinion);
    log_as(s, from, "denounce", name_of(s, from) + " denuncia pubblicamente " + name_of(s, to), record);
    remember(s, "denounce", from, to, name_of(s, from) + " denuncia " + name_of(s, to), record);
    return {true, {}};
}

// --- embargoes -----------------------------------------------------------------------

const Treaty* embargo_by(const GameState& s, const std::string& by, const std::string& target) {
    for (const Treaty& t : s.treaties)
        if (t.type == "embargo" && t.a == by && t.b == target) return &t;
    return nullptr;
}

bool embargoed(const GameState& s, const std::string& a, const std::string& b) { return embargo_by(s, a, b) || embargo_by(s, b, a); }

std::vector<std::string> embargoes_by(const GameState& s, const std::string& tag) {
    std::vector<std::string> out;
    for (const Treaty& t : s.treaties)
        if (t.type == "embargo" && t.a == tag) out.push_back(t.b);
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> embargoes_against(const GameState& s, const std::string& tag) {
    std::vector<std::string> out;
    for (const Treaty& t : s.treaties)
        if (t.type == "embargo" && t.b == tag) out.push_back(t.a);
    std::sort(out.begin(), out.end());
    return out;
}

ActionResult can_declare_embargo(const GameState& s, const std::string& by, const std::string& target) {
    if (by.empty() || !s.campaign.nation(by)) return {false, "nessuno Stato governato"};
    if (target.empty() || !s.campaign.nation(target)) return {false, "Stato bersaglio sconosciuto"};
    if (by == target) return {false, "uno Stato non può imporre un embargo a sé stesso"};
    if (embargo_by(s, by, target)) return {false, "l'embargo contro " + name_of(s, target) + " è già in vigore"};
    return {true, {}};
}

ActionResult declare_embargo(GameState& s, const std::string& by, const std::string& target, bool record) {
    if (auto c = can_declare_embargo(s, by, target); !c.ok) return c;
    sign(s, "embargo", by, target, 0, "proclamato da " + name_of(s, by));  // ED-3.6
    log_as(s, by, "embargo", name_of(s, by) + " proclama un embargo commerciale contro " + name_of(s, target), record);
    remember(s, "embargo", by, target, name_of(s, by) + " proclama un embargo contro " + name_of(s, target), record);
    return {true, {}};
}

ActionResult can_lift_embargo(const GameState& s, const std::string& by, const std::string& target) {
    if (!embargo_by(s, by, target)) return {false, "nessun embargo del nostro Stato contro " + name_of(s, target)};
    return {true, {}};
}

ActionResult lift_embargo(GameState& s, const std::string& by, const std::string& target, bool record) {
    if (auto c = can_lift_embargo(s, by, target); !c.ok) return c;
    if (const Treaty* t = embargo_by(s, by, target)) (void)end_treaty(s, t->id, "terminated", "revocato da " + name_of(s, by));  // ED-3.6
    log_as(s, by, "embargo_lifted", name_of(s, by) + " revoca l'embargo contro " + name_of(s, target), record);
    remember(s, "embargo_lifted", by, target, name_of(s, by) + " revoca l'embargo contro " + name_of(s, target), record);
    return {true, {}};
}

const Proposal* find_proposal(const GameState& s, std::uint64_t id) {
    for (const Proposal& p : s.proposals)
        if (p.id == id) return &p;
    return nullptr;
}

ActionResult answer_proposal(GameState& s, const DiplomacyRules& r, const MovementGraph* g, std::uint64_t id, bool accept, bool record) {
    const Proposal* found = find_proposal(s, id);
    if (!found) return {false, "proposta scaduta o già decisa"};
    const Proposal p = *found;
    s.proposals.erase(std::remove_if(s.proposals.begin(), s.proposals.end(), [&](const Proposal& x) { return x.id == id; }), s.proposals.end());
    static const std::map<std::string, std::string> words = {{"alliance", "l'alleanza"}, {"peace", "la pace bianca"}, {"non_aggression", "il patto di non aggressione"}, {"royal_marriage", "il matrimonio dinastico"},
                                                                {"recognition", "il riconoscimento"}, {"military_access", "l'accesso militare"}, {"guarantee", "la garanzia d'indipendenza"}};
    const std::string what = words.count(p.kind) ? words.at(p.kind) : p.kind;
    if (!accept) {
        change_opinion(s, r, p.from, p.to, r.decline_opinion);
        start_cooldown(s, p.kind, p.from, p.to, r.treaties.cooldown_refused_months);  // ED-3.6: not asked again at once
        if (p.kind == "recognition") note_recognition(s, p.to, p.from, "refused", "richiesta rifiutata", "game");
        log_as(s, p.to, "proposal_declined", name_of(s, p.to) + " rifiuta " + what + " proposta da " + name_of(s, p.from), record);
        remember(s, "proposal_declined", p.to, p.from, "rifiutata: " + what, record);
        return {true, {}};
    }
    // Made now, with today's checks: the world may have changed since the proposal.
    if (auto b = basic_pair(s, p.from, p.to); !b.ok && p.kind != "peace" && p.kind != "recognition") return b;
    if (p.kind == "alliance") {
        if (allied(s, p.from, p.to)) return {false, "già alleati"};
        if (static_cast<int>(allies_of(s, p.from).size()) >= r.alliance_max || static_cast<int>(allies_of(s, p.to).size()) >= r.alliance_max)
            return {false, "una delle due parti ha già il massimo di alleanze"};
        form_alliance(s, p.from, p.to, "proposta da " + name_of(s, p.from) + ", accettata");  // ED-3.6
        log_as(s, p.from, "alliance", name_of(s, p.from) + " e " + name_of(s, p.to) + " stringono un'alleanza", record);
    } else if (p.kind == "peace") {
        if (!at_war(s, p.from, p.to)) return {false, "i due Stati non sono più in guerra"};
        if (auto res = make_peace(s, p.from, p.to, record); !res.ok) return res;
        (void)make_truce(s, p.from, p.to, add_months(s, r.truce_months), {}, "pace bianca proposta da " + name_of(s, p.from));  // ED-3.6
    } else if (p.kind == "non_aggression") {
        if (treaty_between(s, "non_aggression", p.from, p.to)) return {false, "c'è già un patto"};
        sign(s, "non_aggression", p.from, p.to, add_months(s, r.pact_months.empty() ? 60 : r.pact_months.front()), "proposto da " + name_of(s, p.from));
        log_as(s, p.from, "pact", name_of(s, p.from) + " e " + name_of(s, p.to) + " firmano un patto di non aggressione", record);
    } else if (p.kind == "royal_marriage") {
        if (treaty_between(s, "royal_marriage", p.from, p.to)) return {false, "c'è già un matrimonio"};
        sign(s, "royal_marriage", p.from, p.to, 0, "proposto da " + name_of(s, p.from));
        log_as(s, p.from, "marriage", "matrimonio dinastico tra le case di " + name_of(s, p.from) + " e di " + name_of(s, p.to), record);
    } else if (p.kind == "recognition") {  // ED-3.6: from asks to be recognised by to
        if (recognizes(s, p.to, p.from)) return {false, "già riconosciuto"};
        if (!alive(s, p.from) || is_dissolved(s, p.from)) return {false, name_of(s, p.from) + " non esiste più"};
        set_recognition(s, p.to, p.from, true, "richiesta accettata");
        log_as(s, p.to, "recognition", name_of(s, p.to) + " riconosce " + name_of(s, p.from), record);
    } else if (p.kind == "military_access") {  // from asks passage through to's lands
        if (directed_treaty(s, "military_access", p.to, p.from)) return {false, "l'accesso è già in vigore"};
        sign(s, "military_access", p.to, p.from, add_months(s, r.treaties.access_months.empty() ? 60 : r.treaties.access_months.front()), "chiesto da " + name_of(s, p.from));
        s.changes.owners = true;
        log_as(s, p.to, "access", name_of(s, p.to) + " concede l'accesso militare a " + name_of(s, p.from), record);
    } else if (p.kind == "guarantee") {  // from offers to guarantee to
        if (directed_treaty(s, "guarantee", p.from, p.to)) return {false, "la garanzia è già in vigore"};
        sign(s, "guarantee", p.from, p.to, add_months(s, r.treaties.guarantee_months), "offerta da " + name_of(s, p.from));
        log_as(s, p.from, "guarantee", name_of(s, p.from) + " garantisce l'indipendenza di " + name_of(s, p.to), record);
    } else {
        return {false, "proposta sconosciuta"};
    }
    remember(s, p.kind, p.from, p.to, "accettata: " + what, record);
    (void)g;
    return {true, {}};
}

std::vector<DiploRecord> pair_history(const GameState& s, const std::string& a, const std::string& b, std::size_t limit) {
    std::vector<DiploRecord> out;
    for (auto it = s.diplomatic_history.rbegin(); it != s.diplomatic_history.rend() && out.size() < limit; ++it)
        if ((it->a == a && it->b == b) || (it->a == b && it->b == a)) out.push_back(*it);
    return out;
}

// --- monthly systems ----------------------------------------------------------------------

void install_diplomacy(Simulation& simulation, const DiplomacyRules& rules) {
    simulation.add_system("diplomacy", Phase::Monthly, [rules](GameState& s, Rng&) {
        for (auto it = s.opinion_events.begin(); it != s.opinion_events.end();) {
            int& v = it->second;
            v = v > 0 ? std::max(0, v - rules.decay_monthly) : std::min(0, v + rules.decay_monthly);
            it = v == 0 ? s.opinion_events.erase(it) : std::next(it);
        }
        // Ended truces and pacts, expired proposals: said to the player when they concern it.
        auto tell = [&](const std::string& a, const std::string& b, const std::string& kind, const std::string& text) {
            if (!s.player.empty() && (a == s.player || b == s.player)) s.log.push_back({s.today, kind, s.player, text});
            s.diplomatic_history.push_back({s.today, kind, a, b, text});
        };
        for (const Truce& t : s.truces)
            if (t.until <= s.today) tell(t.a, t.b, "truce_ended", "finisce la tregua tra " + name_of(s, t.a) + " e " + name_of(s, t.b));
        (void)expire_treaties(s);  // ED-3.6: every treaty, the peaces with their truces, to the archive
        s.truces.erase(std::remove_if(s.truces.begin(), s.truces.end(), [&](const Truce& t) { return t.until <= s.today; }), s.truces.end());
        std::vector<Proposal> lapsed;
        for (const Proposal& p : s.proposals)
            if (p.expires <= s.today) {
                tell(p.from, p.to, "proposal_expired", "la proposta di " + name_of(s, p.from) + " è scaduta senza risposta");
                lapsed.push_back(p);
            }
        s.proposals.erase(std::remove_if(s.proposals.begin(), s.proposals.end(), [&](const Proposal& p) { return p.expires <= s.today; }), s.proposals.end());
        for (const Proposal& p : lapsed) start_cooldown(s, p.kind, p.from, p.to, rules.treaties.cooldown_refused_months);
        // A state with no land left: its alliances, treaties and proposals end, explicitly.
        std::set<std::string> gone;
        for (const world::Nation& n : s.campaign.nations)
            if (provinces_held(s, n.tag) == 0) gone.insert(n.tag);
        auto ended = [&](const std::string& a, const std::string& b) { return gone.count(a) || gone.count(b); };
        for (const world::Relation& rel : s.campaign.relations)
            if (rel.type == "alliance" && rel.status == "game" && ended(rel.a, rel.b)) tell(rel.a, rel.b, "alliance_broken", "l'alleanza tra " + name_of(s, rel.a) + " e " + name_of(s, rel.b) + " finisce: uno dei due non ha più territorio");
        std::vector<std::pair<std::string, std::string>> lost;
        for (const world::Relation& x : s.campaign.relations)
            if (x.type == "alliance" && x.status == "game" && ended(x.a, x.b)) lost.emplace_back(x.a, x.b);
        for (const auto& [a, b] : lost) (void)end_alliance(s, a, b, "annulled", "senza territorio");  // ED-3.6
        (void)end_treaties_where(s, [&](const Treaty& t) { return ended(t.a, t.b); }, "annulled", "senza territorio");
        s.proposals.erase(std::remove_if(s.proposals.begin(), s.proposals.end(), [&](const Proposal& p) { return ended(p.from, p.to); }), s.proposals.end());
    });
}

int diplomacy_turn(const std::string& tag, int every) { return static_cast<int>(hash64(tag) % static_cast<std::uint64_t>(std::max(1, every))); }

namespace {

// Which states touch which, from the land graph: once per month, not per question.
std::map<std::string, std::set<std::string>> all_borders(const GameState& s, const MovementGraph& g) {
    std::map<std::string, std::set<std::string>> out;
    std::vector<const std::string*> owner(g.vertex_count(), nullptr);
    for (std::size_t v = 0; v < g.vertex_count(); ++v)
        if (const world::ProvinceState* p = s.campaign.state(g.id(static_cast<int>(v))); p && !p->owner.empty()) owner[v] = &p->owner;
    for (std::size_t v = 0; v < g.vertex_count(); ++v) {
        if (!owner[v]) continue;
        for (const int n : g.neighbours(static_cast<int>(v))) {
            const std::string* o = owner[static_cast<std::size_t>(n)];
            if (o && *o != *owner[v]) out[*owner[v]].insert(*o);
        }
    }
    return out;
}

// A proposal of the AI to the player: one of each kind at a time, a chance per evaluation.
void offer(GameState& s, const DiplomacyRules& r, const std::string& kind, const std::string& from, const std::string& to, Rng& rng) {
    for (const Proposal& p : s.proposals)
        if (p.kind == kind && p.from == from && p.to == to) return;
    if (cooling(s, kind, from, to)) return;  // ED-3.6: refused or unanswered not long ago
    if (rng.range(0, 999) >= r.ai_player_offer_chance) return;
    if (kind == "royal_marriage" && (!monarchy(s, from) || !monarchy(s, to))) return;
    s.proposals.push_back({s.next_proposal_id++, kind, from, to, s.today, s.today + r.proposal_days});
    static const std::map<std::string, std::string> words = {{"alliance", "un'alleanza"}, {"peace", "la pace bianca"}, {"non_aggression", "un patto di non aggressione"}, {"royal_marriage", "un matrimonio dinastico"}};
    s.log.push_back({s.today, "proposal_received", to, name_of(s, from) + " propone " + (words.count(kind) ? words.at(kind) : kind) + ": rispondi entro " + std::to_string(r.proposal_days) + " giorni nel suo pannello (Diplomazia)"});
    s.diplomatic_history.push_back({s.today, "proposal", from, to, "proposta: " + (words.count(kind) ? words.at(kind) : kind)});
}

void think(GameState& s, const DiplomacyRules& r, const MilitaryRules& m, const MovementGraph& g, Rng& rng) {
    std::vector<std::string> tags;
    for (const auto& [tag, c] : s.countries) {
        if (tag == s.player || !alive(s, tag)) continue;
        if ((static_cast<int>(s.months_run % static_cast<std::uint64_t>(r.ai_every_months)) + diplomacy_turn(tag, r.ai_every_months)) % r.ai_every_months != 0) continue;
        tags.push_back(tag);
    }
    if (tags.empty()) return;
    const auto touching = all_borders(s, g);
    auto near_of = [&](const std::string& t) -> const std::set<std::string>& {
        static const std::set<std::string> none;
        const auto it = touching.find(t);
        return it == touching.end() ? none : it->second;
    };
    auto view = [&](const std::string& from, const std::string& to) { return opinion_with(s, r, from, to, near_of(from).count(to) > 0).total; };
    for (const std::string& tag : tags) {
        if (!alive(s, tag)) continue;  // lost its last province earlier this month
        const auto enemies = enemies_of(s, tag);
        // 1. Peace: a long war that goes badly or wears the state out ends if the enemy agrees.
        for (const std::string& e : enemies) {
            if (r.structured_peace) break;
            const int months = war_months(s, tag, e);
            if (months < r.ai_peace_after_months) continue;
            const bool losing = war_score(s, tag, e) <= r.ai_peace_losing_score;
            const bool broke = s.countries.at(tag).treasury < 0;
            if (!(losing || broke || months >= r.exhaustion_months)) continue;
            if (e == s.player) offer(s, r, "peace", tag, e, rng);  // the player answers
            else if (can_propose_peace(s, r, tag, e).ok) (void)propose_peace(s, r, tag, e);
        }
        if (!enemies_of(s, tag).empty()) {
            if (s.telemetry) {
                s.telemetry->note(s, tag, "alliance", "seek", "not_considered", "at_war");
                s.telemetry->note(s, tag, "war", "declare", "not_considered", "already_at_war");
            }
            continue;
        }
        const std::set<std::string>& near = near_of(tag);
        // 2. Alliance: the friendliest neighbour (or neighbour's neighbour) that likes us back.
        const TraitEffects fx = effects(s, r, tag);
        if (static_cast<int>(allies_of(s, tag).size()) < r.alliance_max) {
            const int relief = goal_alliance_relief(s, tag);
            const StrategicPlan* plan = plan_of(s, tag);
            const std::string threat = plan && relief > 0 ? plan->target : std::string();
            std::set<std::string> pool(near.begin(), near.end());
            for (const std::string& n : near)
                for (const std::string& nn : near_of(n)) pool.insert(nn);
            pool.erase(tag);
            std::string best;
            int best_score = 0;
            for (const std::string& c : pool) {
                if (allied(s, tag, c)) continue;
                if (cooling(s, "alliance", tag, c) || cooling(s, "alliance", c, tag)) continue;  // ED-3.6: broken or refused not long ago
                const int mine = view(tag, c), theirs = view(c, tag);
                // ED-3.8: a state that fears for its survival or contains a rival accepts a partner it likes less.
                if (mine < r.ai_alliance_min_opinion - relief || theirs < r.ai_alliance_min_opinion) continue;
                // ED-3.6: a partner next to one of its exclaves is worth more (territorial continuity).
                // ED-3.8: and one that also dislikes the threat of its goal (a common enemy).
                const int score = mine + theirs + (guards_exclave(s, tag, c) ? r.treaties.alliance_exclave_bonus : 0) + (threat.empty() || c == threat ? 0 : goal_partner_bonus(s, tag, c, view(c, threat)));
                if (score > best_score) {
                    best_score = score;
                    best = c;
                }
            }
            const bool drawn = !best.empty() && rng.range(0, 999) < r.ai_alliance_chance + fx.alliance_chance;  // the draw only with a candidate, as before
            if (drawn) {
                if (best == s.player) offer(s, r, "alliance", tag, best, rng);
                else {
                    const ActionResult made = propose_alliance(s, r, &g, tag, best);
                    if (s.telemetry) {
                        if (made.ok) s.telemetry->event(s, tag, "alliance", "seek", "executed", "best_mutual_opinion", best, {{"score", best_score}, {"min_opinion", r.ai_alliance_min_opinion}});
                        else s.telemetry->note(s, tag, "alliance", "seek", "failed", "proposal_refused", best, {{"score", best_score}});
                    }
                }
            } else if (s.telemetry) {
                if (best.empty()) s.telemetry->note(s, tag, "alliance", "seek", "rejected", "no_candidate_with_opinion", {}, {{"pool", static_cast<std::int64_t>(pool.size())}, {"min_opinion", r.ai_alliance_min_opinion}});
                else s.telemetry->note(s, tag, "alliance", "seek", "deferred", "chance_not_drawn", best, {{"score", best_score}, {"chance_permille", r.ai_alliance_chance + fx.alliance_chance}});
            }
        } else if (s.telemetry) {
            s.telemetry->note(s, tag, "alliance", "seek", "blocked", "alliance_limit", {}, {{"alliances", static_cast<std::int64_t>(allies_of(s, tag).size())}, {"max", r.alliance_max}});
        }
        // Pacts and marriages with neighbours it likes: prudent and diplomatic rulers more often.
        for (const std::string& n : near) {
            if (treaty_between(s, "non_aggression", tag, n) || allied(s, tag, n) || view(tag, n) < r.pact_accept_opinion + fx.pact_opinion) continue;
            if (static_cast<long long>(men_of(s, n)) * 10 < std::max(1000LL, static_cast<long long>(men_of(s, tag))) * 12) continue;  // only a stronger neighbour is worth a pact
            if (rng.range(0, 999) >= r.ai_pact_chance - fx.pact_opinion * 4) continue;
            const int months = r.pact_months.empty() ? 60 : r.pact_months.front();
            if (n == s.player) offer(s, r, "non_aggression", tag, n, rng);
            else if (can_propose_pact(s, r, &g, tag, n, months).ok) (void)propose_pact(s, r, &g, tag, n, months);
            break;
        }
        if (monarchy(s, tag))
            for (const std::string& n : near) {
                if (!monarchy(s, n) || !heir_of(s, tag) || !heir_of(s, n) || treaty_between(s, "royal_marriage", tag, n) || view(tag, n) < r.marriage_accept_opinion) continue;
                if (rng.range(0, 999) >= r.ai_marriage_chance + fx.alliance_chance / 2) continue;
                if (n == s.player) offer(s, r, "royal_marriage", tag, n, rng);
                else if (can_propose_marriage(s, r, &g, tag, n).ok) (void)propose_marriage(s, r, &g, tag, n);
                break;
            }
        if (m.war.active()) {
            // E4.5.1: a personal union leaves war and peace to the senior.
            if (const CrownUnion* u = union_of(s, tag); u && u->kind == "personal") {
                if (s.telemetry) s.telemetry->note(s, tag, "war", "declare", "not_considered", "junior_in_personal_union", u->senior);
                continue;
            }
            // The foreign house behind a claimant goes to war for it, once the claim has found a following.
            bool went = false;
            for (const auto& [throne, contest] : s.contests)
                if (contest.backer == tag && contest.support >= r.ai_dynastic_war_support && rng.range(0, 999) < r.ai_war_chance + fx.war_chance && declare_war_for(s, r, m, tag, throne, "dynastic", {}, false).ok) {
                    ++s.ai_diagnostics["throne:wars_for_a_claimant"];
                    if (s.telemetry) s.telemetry->event(s, tag, "war", "declare", "executed", "claimant_backed", throne, {{"support", contest.support}});
                    went = true;
                    break;
                }
            if (went) {
                if (s.telemetry) s.telemetry->note(s, tag, "war", "declare", "not_considered", "other_war_declared");
                continue;
            }
            // A subject that dislikes its overlord and can stand up to it, above all when it is busy elsewhere.
            for (const world::Relation& x : s.campaign.relations) {
                if ((x.type != "vassal" && x.type != "tributary") || x.a != tag) continue;
                const std::string over = x.b;
                const long long mine_men = men_of(s, tag), over_men = men_of(s, over);
                const bool busy = !enemies_of(s, over).empty();
                ++s.ai_diagnostics["independence:looked"];
                // E4.5.2: the bond adds to the opinion by itself: with it counted a subject could never want out.
                const auto bond_value = r.relation_opinion.find(x.type);
                const int liking = view(tag, over) - (m.war.refining() && bond_value != r.relation_opinion.end() ? bond_value->second : 0);
                const bool content = liking > (m.war.refining() ? r.ai_independence_max_opinion : r.ai_war_max_opinion);
                // What the overlord could bring: its allies too. An uprising with no chance is not a risk, it is suicide.
                long long against = over_men;
                if (m.war.refining())
                    for (const std::string& ally : allies_of(s, over))
                        if (ally != tag) against += men_of(s, ally);
                const bool too_weak = mine_men <= 0 || mine_men * 1000 < against * (busy ? r.ai_independence_busy : r.ai_independence_strength);
                if (content) ++s.ai_diagnostics["independence:content"];
                if (too_weak) ++s.ai_diagnostics["independence:too_weak"];
                if (s.telemetry) {
                    const DecisionTelemetry::Values v = {{"liking", liking}, {"max_opinion", m.war.refining() ? r.ai_independence_max_opinion : r.ai_war_max_opinion}, {"men", mine_men}, {"against", against},
                                                         {"strength_permille", busy ? r.ai_independence_busy : r.ai_independence_strength}, {"overlord_busy", busy ? 1 : 0}};
                    if (content && too_weak) s.telemetry->note(s, tag, "independence", "rise", "rejected", "content_and_too_weak", over, v);
                    else if (content) s.telemetry->note(s, tag, "independence", "rise", "rejected", "content", over, v);
                    else if (too_weak) s.telemetry->note(s, tag, "independence", "rise", "rejected", "too_weak", over, v);
                }
                if (content || too_weak) continue;
                ++s.ai_diagnostics["independence:could"];
                // The same two tests as before, in the same order: the draw only for a stable state.
                if (s.countries.at(tag).stability < 0) {
                    if (s.telemetry) s.telemetry->note(s, tag, "independence", "rise", "rejected", "unstable", over, {{"stability", s.countries.at(tag).stability}});
                    continue;
                }
                if (rng.range(0, 999) >= r.ai_war_chance + fx.war_chance) {
                    if (s.telemetry) s.telemetry->note(s, tag, "independence", "rise", "deferred", "chance_not_drawn", over, {{"chance_permille", r.ai_war_chance + fx.war_chance}});
                    continue;
                }
                if (declare_war_for(s, r, m, tag, over, "independence", {}, false).ok) {
                    ++s.ai_diagnostics["war:independence_declared"];
                    if (s.telemetry) s.telemetry->event(s, tag, "independence", "rise", "executed", "could_and_drawn", over, {{"men", mine_men}, {"against", against}});
                    went = true;
                } else if (s.telemetry) {
                    s.telemetry->note(s, tag, "independence", "rise", "failed", "declaration_refused", over);
                }
                break;
            }
            if (went) {
                if (s.telemetry) s.telemetry->note(s, tag, "war", "declare", "not_considered", "other_war_declared");
                continue;
            }
            // E4.5.2: a marriage and a throne with no heir: a claim the AI sees, whatever else it thinks of that court.
            if (m.war.refining() && s.countries.at(tag).stability >= 0 && men_of(s, tag) > 0 && goal_allows_offensive_war(s, tag))
                for (const std::string& n : near) {
                    const auto court = s.courts.find(n);
                    if (!treaty_between(s, "royal_marriage", tag, n) || court == s.courts.end() || court->second.heir != 0 || court->second.ruler == 0) continue;
                    ++s.ai_diagnostics["dynastic:claim_seen"];
                    const long long theirs = std::max(1000, men_of(s, n));
                    if (static_cast<long long>(men_of(s, tag)) * 1000 < theirs * std::max<std::int64_t>(1000, r.ai_war_strength_permille + fx.war_strength) || !can_prosecute_war(s, m, g, tag, n)) continue;
                    ++s.ai_diagnostics["dynastic:claim_could"];
                    if (const ActionResult can = can_declare_for(s, m, tag, n, "dynastic", {}); !can.ok) {
                        ++s.ai_diagnostics["dynastic:refused:" + can.reason.substr(0, can.reason.find(' '))];
                        continue;
                    }
                    if (rng.range(0, 999) < r.ai_war_chance + fx.war_chance && declare_war_for(s, r, m, tag, n, "dynastic", {}, false).ok) {
                        ++s.ai_diagnostics["dynastic:war_declared"];
                        if (s.telemetry) s.telemetry->event(s, tag, "war", "declare", "executed", "dynastic_claim", n);
                        went = true;
                        break;
                    }
                }
            if (went) {
                if (s.telemetry) s.telemetry->note(s, tag, "war", "declare", "not_considered", "other_war_declared");
                continue;
            }
        }
        // 3. War: on the weakest neighbour it dislikes, when strong, stable and with money;
        // not while its own house burns, and a neighbour in turmoil looks weaker.
        const CountryEconomy& c = s.countries.at(tag);
        ++s.ai_diagnostics["war_gate:states_looking"];
        if (c.stability < 0) ++s.ai_diagnostics["war_gate:state_unstable"];
        else if (treasury_account(s, tag) < r.ai_war_min_treasury) ++s.ai_diagnostics["war_gate:state_too_poor"];
        if (c.stability < 0 || treasury_account(s, tag) < r.ai_war_min_treasury) {
            if (s.telemetry) s.telemetry->note(s, tag, "war", "declare", "rejected", c.stability < 0 ? "unstable" : "insufficient_treasury", {}, {{"stability", c.stability}, {"treasury", treasury_account(s, tag)}, {"min_treasury", r.ai_war_min_treasury}});
            continue;
        }
        if (const auto own = s.polities.find(tag); own != s.polities.end() && own->second.crisis.level > r.war_max_own_crisis) {
            ++s.ai_diagnostics["war_gate:state_in_crisis"];
            if (s.telemetry) s.telemetry->note(s, tag, "war", "declare", "rejected", "own_crisis", {}, {{"crisis_level", own->second.crisis.level}, {"max", r.war_max_own_crisis}});
            continue;
        }
        // ED-3.8: a state whose goal is to consolidate, survive or rebuild begins no war of its own choosing.
        if (!goal_allows_offensive_war(s, tag)) {
            const StrategicPlan* plan = plan_of(s, tag);
            ++s.ai_diagnostics["war_gate:goal_" + plan->goal];
            if (s.telemetry) s.telemetry->note(s, tag, "war", "declare", "rejected", "goal_" + plan->goal, plan->target, {{"goal_score", plan->score}});
            continue;
        }
        const long long mine = std::max(1000, men_of(s, tag)) * (1000 - internal_weakness(s, r, tag)) / 1000;
        std::string target;
        long long weakest = 0;
        // ED-3.8: the target of a recovery comes first when it is eligible; among the others a remembered enemy looks
        // weaker (the choice only: whether the war can be borne is still judged on the real forces).
        const StrategicPlan* plan = plan_of(s, tag);
        bool goal_target = false;
        for (const std::string& n : near) {
            ++s.ai_diagnostics["war_gate:neighbours_seen"];
            if (const ActionResult can = can_declare_war(s, m, tag, n); !can.ok) {
                ++s.ai_diagnostics["war_gate:refused:" + can.reason.substr(0, can.reason.find(' '))];
                if (s.telemetry) {
                    // The words of can_declare_war (military.cpp), as stable codes; a bond names its relations.
                    const std::string& w = can.reason;
                    const std::string code = w.rfind("patto", 0) == 0 ? "non_aggression_pact" : w.rfind("tregua", 0) == 0 ? "truce" : w.rfind("c'è un legame", 0) == 0 ? "bond:" + relation_types_between(s, m.access_relations, tag, n)
                                           : w.rfind("i due Stati hanno lo stesso sovrano", 0) == 0 ? "same_ruler" : w.rfind("già in guerra", 0) == 0 ? "already_at_war" : "invalid_target";
                    s.telemetry->note(s, tag, "war", "target", "blocked", code, n);
                }
                continue;
            }
            if (allied(s, tag, n)) {
                ++s.ai_diagnostics["war_gate:allied"];
                if (s.telemetry) s.telemetry->note(s, tag, "war", "target", "blocked", "bond:alliance", n);
                continue;
            }
            if (view(tag, n) > r.ai_war_max_opinion) {
                ++s.ai_diagnostics["war_gate:opinion_too_high"];
                if (s.telemetry) s.telemetry->note(s, tag, "war", "target", "rejected", "opinion_too_high", n, {{"opinion", view(tag, n)}, {"max_opinion", r.ai_war_max_opinion}});
                continue;
            }
            long long theirs = std::max(1000, men_of(s, n)) * (1000 - internal_weakness(s, r, n)) / 1000;
            for (const std::string& a : allies_of(s, n))
                if (a != tag) theirs += std::max(1000, men_of(s, a)) * (1000 - internal_weakness(s, r, a)) / 1000;
            if (mine * 1000 < theirs * std::max<std::int64_t>(1000, r.ai_war_strength_permille + fx.war_strength)) {
                ++s.ai_diagnostics["war_gate:too_strong"];
                if (s.telemetry) s.telemetry->note(s, tag, "war", "target", "rejected", "risk_too_high", n, {{"mine", mine}, {"theirs", theirs}, {"strength_permille", std::max<std::int64_t>(1000, r.ai_war_strength_permille + fx.war_strength)}});
                continue;
            }
            // E4.5.2: not a war it could not fight: nothing it can reach, or walls it cannot even close.
            if (m.war.refining() && !can_prosecute_war(s, m, g, tag, n)) {
                ++s.ai_diagnostics["war:not_declared_cannot_prosecute"];
                if (s.telemetry) s.telemetry->note(s, tag, "war", "target", "rejected", "cannot_prosecute", n);
                continue;
            }
            const int grudge = grievance_discount(s, tag, n);
            if (s.telemetry) s.telemetry->note(s, tag, "war", "target", "selected", "eligible", n, {{"mine", mine}, {"theirs", theirs}, {"grievance_permille", grudge}});
            if (goal_target) continue;
            if (plan && plan->goal == "recover" && plan->target == n) {
                goal_target = true;
                weakest = theirs;
                target = n;
                ++s.ai_diagnostics["war_gate:goal_target_eligible"];
                continue;
            }
            const long long seen = theirs * (1000 - grudge) / 1000;
            if (target.empty() || seen < weakest) {
                weakest = seen;
                target = n;
                if (grudge > 0) ++s.ai_diagnostics["war_gate:remembered_enemy_ranked"];
            }
        }
        if (!target.empty()) ++s.ai_diagnostics["war_gate:had_a_target"];
        const int chance = r.ai_war_chance + fx.war_chance + (target.empty() ? 0 : goal_war_chance(s, tag, target));
        const bool drawn = !target.empty() && rng.range(0, 999) < chance;  // the draw only with a target, as before
        if (drawn) {
            const ActionResult declared = declare_war_on(s, r, m, tag, target);
            if (declared.ok) ++s.ai_diagnostics["war_gate:declared"];
            if (declared.ok && goal_target) ++s.ai_diagnostics["war_gate:declared_for_goal_recover"];
            if (s.telemetry) {
                if (declared.ok) s.telemetry->event(s, tag, "war", "declare", "executed", goal_target ? "goal_recover" : "weakest_eligible_neighbour", target, {{"mine", mine}, {"theirs", weakest}, {"chance_permille", chance}});
                else s.telemetry->note(s, tag, "war", "declare", "failed", "declaration_refused", target);
            }
        } else if (s.telemetry) {
            if (target.empty()) s.telemetry->note(s, tag, "war", "declare", "rejected", "no_eligible_target", {}, {{"neighbours", static_cast<std::int64_t>(near.size())}});
            else s.telemetry->note(s, tag, "war", "declare", "deferred", "chance_not_drawn", target, {{"chance_permille", chance}});
        }
    }
}

}  // namespace

int internal_weakness(const GameState& s, const DiplomacyRules& r, const std::string& tag) {
    const auto p = s.polities.find(tag);
    if (p == s.polities.end()) return 0;
    const int level = std::clamp(p->second.crisis.level, 0, 3);
    int w = r.crisis_weakness.size() == 4 ? r.crisis_weakness[static_cast<std::size_t>(level)] : 0;
    if (p->second.revolution.active && p->second.revolution.civil_war) w = std::max(w, r.civil_war_weakness);
    if (const auto contest = s.contests.find(tag); contest != s.contests.end() && contest->second.civil_war) w = std::max(w, r.civil_war_weakness);  // E4.5.1
    for (const auto& [id, cw] : s.civil_wars)  // ED-3.2: a civil war of the rebellion system weakens the state as much
        if (cw.state == tag && cw.status != "ended") w = std::max(w, r.civil_war_weakness);
    return std::clamp(w, 0, 900);
}

void install_diplomatic_ai(Simulation& simulation, const DiplomacyRules& rules, const MilitaryRules& military, std::shared_ptr<const MovementGraph> graph) {
    simulation.add_system("ai_diplomacy", Phase::Monthly, [rules, military, graph](GameState& s, Rng& rng) {
        if (graph) think(s, rules, military, *graph, rng);
    });
}

}  // namespace aeternum::sim

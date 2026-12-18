#include "sim/strategy.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>

#include "sim/currency.hpp"
#include "sim/diplomacy.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/movement_graph.hpp"
#include "sim/simulation.hpp"

namespace aeternum::sim {

namespace {

using json = nlohmann::json;

const StrategyRules& rules_of(const GameState& s) {
    static const StrategyRules none;
    return s.strategy_rules ? *s.strategy_rules : none;
}

int reliability_of(const std::string& r) {
    if (r == "documented" || r == "simulated" || r.empty()) return 1000;
    if (r == "reconstruction" || r == "migrated") return 600;
    return 500;  // incomplete, unverified
}

void add_known(StrategicMemory& m, const std::string& a, const std::string& b) {
    std::vector<std::string>& v = m.known[a];
    const auto it = std::lower_bound(v.begin(), v.end(), b);
    if (it == v.end() || *it != b) v.insert(it, b);
}

void pair_fact(StrategicMemory& m, const std::string& a, const std::string& b, MemoryFact f) {
    if (a.empty() || b.empty() || a == b) return;
    m.pairs[a + ">" + b].push_back(f);
    add_known(m, a, b);
    int& last = m.last_day[a];
    last = std::max(last, f.day);
}

void self_fact(StrategicMemory& m, const std::string& tag, MemoryFact f) {
    if (tag.empty()) return;
    m.self[tag].push_back(f);
    int& last = m.last_day[tag];
    last = std::max(last, f.day);
}

// One chronicle event into the memory of the states that took part in it. A pure function of the event and of the events
// before it (a war joined reads its declaration), so the memory rebuilt from a loaded chronicle is the one kept in play.
void read_event(const GameState& s, StrategicMemory& m, const ChronicleEvent& e) {
    MemoryFact f;
    f.day = e.day;
    f.importance = e.importance;
    f.reliability = reliability_of(e.reliability);
    f.event = e.id;
    const std::string other = e.others.empty() ? std::string() : e.others.front();
    if (e.kind == "war_ended" && !other.empty()) {
        f.kind = 'W';
        pair_fact(m, e.subject, other, f);
        pair_fact(m, other, e.subject, f);
        return;
    }
    if (e.kind == "war_joined" && !other.empty()) {
        // The joiner fought against `other`: on the side of whoever `other` was fighting in the declaration of the episode.
        const ChronicleEvent* root = e.war ? chronicle_event(s, e.war) : nullptr;
        if (!root || root->others.empty()) return;
        const std::string side = other == root->others.front() ? root->subject : other == root->subject ? root->others.front() : std::string();
        f.kind = 'A';
        pair_fact(m, e.subject, side, f);
        pair_fact(m, side, e.subject, f);
        return;
    }
    if (e.category == "territory") {
        std::map<std::pair<std::string, std::string>, int> moved;  // (before, after) -> provinces
        for (const std::string& v : e.values) {
            const auto a = v.find('|');
            if (a == std::string::npos || v.compare(0, a, "capital") == 0) continue;
            const auto b = v.find('|', a + 1);
            const auto c = b == std::string::npos ? b : v.find('|', b + 1);
            if (c == std::string::npos) continue;
            const std::string before = v.substr(a + 1, b - a - 1), after = v.substr(b + 1, c - b - 1);
            if (!before.empty() && !after.empty() && before != after) ++moved[{before, after}];
        }
        for (const auto& [ab, n] : moved) {
            f.amount = n;
            f.kind = 'L';
            pair_fact(m, ab.first, ab.second, f);
            f.kind = 'G';
            pair_fact(m, ab.second, ab.first, f);
            if (e.kind == "cession") {
                f.kind = 'P';
                self_fact(m, ab.first, f);
            }
        }
        return;
    }
    if (e.kind == "violation" && !other.empty()) {
        f.kind = 'V';
        pair_fact(m, other, e.subject, f);
        return;
    }
    if ((e.kind == "recognition_refused" || e.kind == "recognition_revoked") && !other.empty()) {
        f.kind = 'R';
        pair_fact(m, other, e.subject, f);
        return;
    }
    if (e.source != "political") return;
    static const std::map<std::string, char> own{{"civil_war", 'C'},        {"government_victory", 'E'}, {"rebel_victory", 'E'}, {"compromise", 'E'},
                                                 {"regime", 'X'},           {"dynasty_extinct", 'D'},    {"insurrection", 'Q'},   {"state_founded", 'N'},
                                                 {"independence", 'N'},     {"secession", 'N'},          {"restoration", 'N'}};
    if (const auto k = own.find(e.kind); k != own.end()) {
        f.kind = k->second;
        self_fact(m, e.subject, f);
    }
}

// Weight of a fact today, thousandths: H / (H + age), never zero; a major event keeps a floor.
int weight(const StrategyRules& r, const MemoryFact& f, int today) {
    const long long h = static_cast<long long>(std::max(1, r.half_life_years)) * 365;
    const long long age = std::max(0, today - f.day);
    long long w = h * 1000 / (h + age);
    if (f.importance >= kMajor) w = std::max<long long>(w, r.floor_permille);
    return static_cast<int>(w * f.reliability / 1000);
}

int men_of(const GameState& s, const std::string& tag) {
    int men = 0;
    for (const auto& [id, a] : s.armies)
        if (a.owner == tag) men += a.men();
    return men;
}

// Forces as the neighbours see them: men, less what its internal politics takes away (sim/diplomacy.hpp).
long long forces(const GameState& s, const std::string& tag) {
    const long long men = std::max(1000, men_of(s, tag));
    const int weak = s.diplomacy_rules ? internal_weakness(s, *s.diplomacy_rules, tag) : 0;
    return men * (1000 - weak) / 1000;
}

long long with_allies(const GameState& s, const std::string& tag, const std::string& except) {
    long long sum = forces(s, tag);
    for (const std::string& a : allies_of(s, tag))
        if (a != except) sum += forces(s, a);
    return sum;
}

bool rivals_in_scenario(const GameState& s, const std::string& a, const std::string& b) {
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == "rivalry" && ((r.a == a && r.b == b) || (r.a == b && r.b == a))) return true;
    return false;
}

bool in_civil_war(const GameState& s, const std::string& tag) {
    for (const auto& [id, w] : s.civil_wars)
        if (w.state == tag && w.status != "ended") return true;
    if (const auto p = s.polities.find(tag); p != s.polities.end() && p->second.revolution.active && p->second.revolution.civil_war) return true;
    if (const auto c = s.contests.find(tag); c != s.contests.end() && c->second.civil_war) return true;
    return false;
}

bool armed_movement(const GameState& s, const std::string& tag) {
    for (const auto& [id, m] : s.movements)
        if (m.state == tag && m.active() && m.armed()) return true;
    return false;
}

int goal_order(const std::string& g) {
    static const std::vector<std::string> order{"survive", "consolidate", "rebuild", "recover", "contain", "expand", "secure"};
    const auto it = std::find(order.begin(), order.end(), g);
    return static_cast<int>(it - order.begin());
}

bool is_emergency(const std::string& g) { return g == "survive" || g == "consolidate"; }

int months_of_days(int days) { return days / 30; }

}  // namespace

StrategyRules load_strategy_rules(const std::filesystem::path& file, geo::IssueLog& log) {
    StrategyRules r;
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        log.warn("strategy.missing", file.generic_string() + ": not found, the defaults of sim/strategy.hpp are used");
        return r;
    }
    const json j = json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        log.warn("strategy.json", file.generic_string() + ": not a JSON object, the defaults are used");
        return r;
    }
    auto get = [&](const char* block, const char* key, int& v) {
        if (j.contains(block) && j[block].is_object() && j[block].contains(key) && j[block][key].is_number_integer()) v = j[block][key].get<int>();
    };
    if (j.contains("enabled") && j["enabled"].is_boolean()) r.enabled = j["enabled"].get<bool>();
    get("plans", "review_months", r.review_months);
    get("plans", "min_hold_months", r.min_hold_months);
    get("plans", "emergency_score", r.emergency_score);
    get("plans", "switch_margin", r.switch_margin);
    get("memory", "half_life_years", r.half_life_years);
    get("memory", "floor_permille", r.floor_permille);
    get("memory", "war_grievance", r.war_grievance);
    get("memory", "war_grievance_per_level", r.war_grievance_per_level);
    get("memory", "province_grievance", r.province_grievance);
    get("memory", "province_grievance_max", r.province_grievance_max);
    get("memory", "ally_gratitude", r.ally_gratitude);
    get("memory", "memory_min", r.memory_min);
    get("memory", "memory_max", r.memory_max);
    get("memory", "rival_wars", r.rival_wars);
    get("memory", "rival_years", r.rival_years);
    get("goals", "threat_permille", r.threat_permille);
    get("goals", "recover_years", r.recover_years);
    get("goals", "recover_strength_permille", r.recover_strength_permille);
    get("goals", "rebuild_years", r.rebuild_years);
    get("goals", "consolidate_years", r.consolidate_years);
    get("effects", "peace_tolerance_consolidate", r.peace_tolerance_consolidate);
    get("effects", "peace_tolerance_survive", r.peace_tolerance_survive);
    get("effects", "peace_tolerance_rebuild", r.peace_tolerance_rebuild);
    get("effects", "alliance_opinion_relief", r.alliance_opinion_relief);
    get("effects", "common_enemy_bonus", r.common_enemy_bonus);
    get("effects", "recover_war_chance", r.recover_war_chance);
    get("effects", "grievance_target_permille", r.grievance_target_permille);
    get("effects", "survive_negotiate_ratio", r.survive_negotiate_ratio);
    if (r.review_months < 1 || r.half_life_years < 1 || r.memory_min > 0 || r.memory_max < 0) {
        log.warn("strategy.values", file.generic_string() + ": review_months and half_life_years >= 1, memory_min <= 0 <= memory_max; the defaults are used");
        return StrategyRules{};
    }
    return r;
}

// --- memory ---------------------------------------------------------------------------------------------------------

const StrategicMemory& strategic_memory(const GameState& s) {
    StrategicMemory& m = s.strategic_memory;
    const auto& events = s.chronicle.events;
    if (m.upto > events.size()) m = StrategicMemory{};  // a chronicle replaced (a load): read again from the start
    for (; m.upto < events.size(); ++m.upto) read_event(s, m, events[m.upto]);
    return m;
}

MemorySummary remember_of(const GameState& s, const std::string& from, const std::string& to) {
    MemorySummary out;
    if (!s.strategy_rules || !s.chronicle.built) return out;
    const StrategicMemory& m = strategic_memory(s);
    const auto it = m.pairs.find(from + ">" + to);
    if (it == m.pairs.end()) return out;
    const StrategyRules& r = *s.strategy_rules;
    int recent_wars = 0;
    for (const MemoryFact& f : it->second) {
        const int w = weight(r, f, s.today);
        const int age = s.today - f.day;
        switch (f.kind) {
            case 'W':
                ++out.wars;
                out.last_war = std::max(out.last_war, f.day);
                out.grievance += (r.war_grievance + std::max(0, f.importance - kNormal) * r.war_grievance_per_level) * w / 1000;
                if (age <= r.rival_years * 365) ++recent_wars;
                break;
            case 'L':
                out.provinces_lost += f.amount;
                out.grievance += std::min(r.province_grievance_max, r.province_grievance * f.amount) * w / 1000;
                if (age <= r.recover_years * 365) out.lost_recently += f.amount;
                break;
            case 'G': out.provinces_gained += f.amount; break;
            case 'A':
                ++out.wars_together;
                out.gratitude += r.ally_gratitude * w / 1000;
                break;
            case 'V': ++out.violations; break;  // weighed by the trust of ED-3.6 already: not counted twice
            case 'R': ++out.refusals; break;
            default: break;
        }
    }
    out.rival = recent_wars >= r.rival_wars;
    out.opinion = std::clamp(out.gratitude - out.grievance, r.memory_min, r.memory_max);
    return out;
}

int memory_opinion(const GameState& s, const std::string& from, const std::string& to) {
    if (!s.strategy_rules || !s.strategy_rules->enabled || !s.chronicle.built) return 0;
    return remember_of(s, from, to).opinion;
}

const std::vector<std::string>& remembered_states(const GameState& s, const std::string& tag) {
    static const std::vector<std::string> none;
    const StrategicMemory& m = strategic_memory(s);
    const auto it = m.known.find(tag);
    return it == m.known.end() ? none : it->second;
}

int own_facts_since(const GameState& s, const std::string& tag, char kind, int day) {
    const StrategicMemory& m = strategic_memory(s);
    const auto it = m.self.find(tag);
    if (it == m.self.end()) return 0;
    int n = 0;
    for (auto f = it->second.rbegin(); f != it->second.rend() && f->day >= day; ++f)
        if (f->kind == kind) n += f->amount;
    return n;
}

// --- effects --------------------------------------------------------------------------------------------------------

const StrategicPlan* plan_of(const GameState& s, const std::string& tag) {
    if (!s.strategy_rules || !s.strategy_rules->enabled) return nullptr;
    const auto it = s.strategies.find(tag);
    return it == s.strategies.end() ? nullptr : &it->second;
}

bool goal_allows_offensive_war(const GameState& s, const std::string& tag) {
    const StrategicPlan* p = plan_of(s, tag);
    return !p || !(p->goal == "consolidate" || p->goal == "survive" || p->goal == "rebuild");
}

int goal_war_chance(const GameState& s, const std::string& tag, const std::string& target) {
    const StrategicPlan* p = plan_of(s, tag);
    return p && p->goal == "recover" && p->target == target ? rules_of(s).recover_war_chance : 0;
}

int grievance_discount(const GameState& s, const std::string& tag, const std::string& target) {
    if (!plan_of(s, tag)) return 0;
    return std::min(rules_of(s).grievance_target_permille, remember_of(s, tag, target).grievance * 5);
}

int goal_alliance_relief(const GameState& s, const std::string& tag) {
    const StrategicPlan* p = plan_of(s, tag);
    return p && (p->goal == "survive" || p->goal == "contain") ? rules_of(s).alliance_opinion_relief : 0;
}

int goal_partner_bonus(const GameState& s, const std::string& tag, const std::string& partner, int partner_opinion_of_threat) {
    const StrategicPlan* p = plan_of(s, tag);
    if (!p || p->target.empty() || partner == p->target || !(p->goal == "survive" || p->goal == "contain")) return 0;
    return partner_opinion_of_threat < 0 ? rules_of(s).common_enemy_bonus : 0;
}

int goal_peace_tolerance(const GameState& s, const std::string& tag) {
    const StrategicPlan* p = plan_of(s, tag);
    if (!p) return 0;
    const StrategyRules& r = rules_of(s);
    return p->goal == "consolidate" ? r.peace_tolerance_consolidate : p->goal == "survive" ? r.peace_tolerance_survive : p->goal == "rebuild" ? r.peace_tolerance_rebuild : 0;
}

int goal_negotiate_ratio(const GameState& s, const std::string& tag, int normal) {
    const StrategicPlan* p = plan_of(s, tag);
    if (!p || !(p->goal == "survive" || p->goal == "rebuild")) return normal;
    return std::min(normal, rules_of(s).survive_negotiate_ratio);
}

const char* strategic_goal_name(const std::string& g) {
    return g == "consolidate" ? "consolidamento interno" : g == "survive" ? "sopravvivenza" : g == "rebuild" ? "ricostruzione" : g == "recover" ? "recupero dei territori"
         : g == "contain" ? "contenimento di un rivale" : g == "expand" ? "espansione" : g == "secure" ? "difesa dei confini" : "nessuno";
}

// --- goals ----------------------------------------------------------------------------------------------------------

std::vector<GoalOption> weigh_goals(const GameState& s, const MovementGraph& g, const std::string& tag) {
    const StrategyRules& r = rules_of(s);
    std::vector<GoalOption> out;
    const auto c = s.countries.find(tag);
    if (c == s.countries.end()) return out;
    const std::int64_t stability = c->second.stability;
    const int today = s.today;
    const std::vector<std::string> near = neighbours_of(s, g, tag);
    const long long mine = forces(s, tag);
    const std::vector<std::string> enemies = enemies_of(s, tag);
    const DiplomacyRules* d = s.diplomacy_rules.get();

    // Consolidation: a house that burns comes first.
    {
        GoalOption o{"consolidate", "", "", 0, {}};
        const int crisis = s.polities.count(tag) ? s.polities.at(tag).crisis.level : 0;
        const bool civil = in_civil_war(s, tag), armed = armed_movement(s, tag);
        const int since = today - r.consolidate_years * 365;
        const int recent = own_facts_since(s, tag, 'X', since) + own_facts_since(s, tag, 'D', since) + own_facts_since(s, tag, 'E', since) + own_facts_since(s, tag, 'N', since);
        std::vector<std::pair<int, const char*>> f{{stability < 0 ? static_cast<int>(std::min<std::int64_t>(500, -stability / 6)) : 0, "unstable"},
                                                   {crisis * 150, "political_crisis"},
                                                   {civil ? 900 : 0, "civil_war"},
                                                   {armed ? 500 : 0, "armed_rebellion"},
                                                   {recent > 0 ? 300 : 0, "new_order"}};
        std::stable_sort(f.begin(), f.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        int rest = 0;
        for (std::size_t i = 1; i < f.size(); ++i) rest += f[i].first;
        o.score = std::min(1000, f.front().first + rest / 4);
        o.reason = f.front().second;
        o.factors = {{"stability", stability}, {"crisis_level", crisis}, {"civil_war", civil ? 1 : 0}, {"armed_rebellion", armed ? 1 : 0}, {"recent_changes", recent}};
        if (o.score > 0) out.push_back(o);
    }
    // Survival: a hostile neighbour, with its allies, far stronger; or a war that is being lost.
    {
        GoalOption o{"survive", "", "hostile_neighbour_stronger", 0, {}};
        long long worst = 0;
        for (const std::string& n : near) {
            const MemorySummary mem = remember_of(s, tag, n);
            const bool at_war = std::find(enemies.begin(), enemies.end(), n) != enemies.end();
            const int view = d ? opinion(s, *d, &g, n, tag).total : 0;
            if (!(at_war || mem.rival || mem.grievance >= 20 || view <= -20 || rivals_in_scenario(s, tag, n))) continue;
            const long long ratio = with_allies(s, n, tag) * 1000 / std::max(1LL, mine);
            if (ratio > worst) {
                worst = ratio;
                o.target = n;
            }
        }
        if (worst >= r.threat_permille) o.score = static_cast<int>(std::min<long long>(1000, 400 + (worst - r.threat_permille) / 5));
        for (const std::string& e : enemies)
            if (war_score(s, tag, e) <= -40 && o.score < 800) {
                o.score = 800;
                o.target = e;
                o.reason = "losing_war";
            }
        o.factors = {{"threat_permille", worst}, {"forces", mine}};
        if (o.score > 0) out.push_back(o);
    }
    // Rebuilding: a war lost not long ago, a treasury in the red.
    {
        GoalOption o{"rebuild", "", "", 0, {}};
        int lost_day = 0;
        if (const auto it = strategic_memory(s).self.find(tag); it != strategic_memory(s).self.end())
            for (auto f = it->second.rbegin(); f != it->second.rend(); ++f)
                if (f->kind == 'P') {
                    lost_day = f->day;
                    break;
                }
        const int years = lost_day ? (today - lost_day) / 365 : 9999;
        const int lost = years < r.rebuild_years ? std::max(0, 600 - 40 * years) : 0;
        const bool broke = c->second.treasury < 0 || c->second.debt() > 0;
        o.score = std::max(lost, broke ? 400 : 0);
        o.reason = lost >= (broke ? 400 : 0) ? "war_lost" : "finances";
        o.factors = {{"years_since_lost_war", lost_day ? years : -1}, {"treasury", c->second.treasury}, {"debt", c->second.debt()}};
        if (o.score > 0) out.push_back(o);
    }
    // Recovery: provinces it claims or lost not long ago, held by a neighbour it can stand up to.
    if (stability >= 0) {
        std::map<std::string, int> claimed;
        for (const auto& [id, p] : s.campaign.provinces)
            if (!p.owner.empty() && p.owner != tag && std::find(p.claims.begin(), p.claims.end(), tag) != p.claims.end()) ++claimed[p.owner];
        GoalOption best{"recover", "", "claims_and_losses", 0, {}};
        for (const std::string& n : near) {
            const int lost = remember_of(s, tag, n).lost_recently;
            const int cl = claimed.count(n) ? claimed.at(n) : 0;
            if (cl == 0 && lost == 0) continue;
            const long long theirs = with_allies(s, n, tag);
            const bool feasible = mine * 1000 >= theirs * r.recover_strength_permille;
            const int score = feasible ? std::min(800, 300 + 60 * cl + 20 * lost) : 0;
            if (score > best.score) {
                best.score = score;
                best.target = n;
                best.factors = {{"claimed_provinces", cl}, {"lost_recently", lost}, {"forces", mine}, {"theirs", theirs}};
            }
        }
        if (best.score > 0) out.push_back(best);
    }
    // Containment: a rival neighbour stronger than us, but not overwhelming.
    {
        GoalOption best{"contain", "", "rival_neighbour", 0, {}};
        for (const std::string& n : near) {
            if (!(remember_of(s, tag, n).rival || rivals_in_scenario(s, tag, n))) continue;
            const long long ratio = with_allies(s, n, tag) * 1000 / std::max(1LL, mine);
            if (ratio < 1000 || ratio >= r.threat_permille * 5 / 3) continue;
            if (450 > best.score) {
                best.score = 450;
                best.target = n;
                best.factors = {{"ratio_permille", ratio}};
            }
        }
        if (best.score > 0) out.push_back(best);
    }
    // Expansion: stable, with money, at peace, with a weaker neighbour.
    if (stability >= 0 && enemies.empty() && d && treasury_account(s, tag) >= d->ai_war_min_treasury) {
        int weaker = 0;
        for (const std::string& n : near)
            if (mine * 1000 >= with_allies(s, n, tag) * d->ai_war_strength_permille) ++weaker;
        if (weaker > 0) out.push_back({"expand", "", "weaker_neighbours", 350, {{"weaker_neighbours", weaker}, {"forces", mine}}});
    }
    out.push_back({"secure", "", "status_quo", 250, {{"neighbours", static_cast<std::int64_t>(near.size())}}});
    std::stable_sort(out.begin(), out.end(), [](const GoalOption& a, const GoalOption& b) { return a.score != b.score ? a.score > b.score : goal_order(a.goal) < goal_order(b.goal); });
    return out;
}

void review_plans(GameState& s, const MovementGraph& g) {
    const StrategyRules& r = rules_of(s);
    // States gone: their plans go (their memory stays in the chronicle).
    std::map<std::string, int> owned;  // one pass over the provinces, not one per state
    for (const auto& [id, p] : s.campaign.provinces)
        if (!p.owner.empty()) ++owned[p.owner];
    auto alive = [&](const std::string& t) { return owned.count(t) && !is_dissolved(s, t); };
    for (auto it = s.strategies.begin(); it != s.strategies.end();) it = alive(it->first) ? std::next(it) : s.strategies.erase(it);
    const StrategicMemory& memory = strategic_memory(s);
    for (const auto& [tag, c] : s.countries) {
        if (tag == s.player || !alive(tag)) continue;
        const auto found = s.strategies.find(tag);
        const bool turn = (static_cast<int>(s.months_run % static_cast<std::uint64_t>(r.review_months)) + diplomacy_turn(tag, r.review_months)) % r.review_months == 0;
        const auto last = memory.last_day.find(tag);
        const bool news = found != s.strategies.end() && last != memory.last_day.end() && last->second > found->second.checked;
        if (found != s.strategies.end() && !turn && !news) continue;
        const std::vector<GoalOption> options = weigh_goals(s, g, tag);
        if (options.empty()) continue;
        const GoalOption& best = options.front();
        if (found == s.strategies.end()) {
            s.strategies[tag] = {best.goal, best.target, s.today, s.today, best.score, best.reason, best.factors, 0};
            ++s.ai_diagnostics["strategy:first:" + best.goal];
            if (s.telemetry) s.telemetry->event(s, tag, "strategy", "goal", "selected", best.reason, best.target, {{"score", best.score}});
            continue;
        }
        StrategicPlan& p = found->second;
        p.checked = s.today;
        // The current goal weighed again today (0: its conditions are gone).
        const GoalOption* current = nullptr;
        for (const GoalOption& o : options)
            if (o.goal == p.goal && (o.target == p.target || o.target.empty() || p.target.empty())) {
                current = &o;
                break;
            }
        const int now = current ? current->score : 0;
        if (best.goal == p.goal && best.target == p.target) {
            p.score = best.score;
            p.reason = best.reason;
            p.factors = best.factors;
            ++s.ai_diagnostics["strategy:kept"];
            continue;
        }
        const bool held = months_of_days(s.today - p.since) < r.min_hold_months;
        const bool emergency = is_emergency(best.goal) && best.score >= r.emergency_score && !is_emergency(p.goal);
        const bool better = now == 0 || best.score >= now + r.switch_margin;
        if ((held && !emergency) || !better) {
            if (current) {
                p.score = current->score;
                p.factors = current->factors;
            }
            ++s.ai_diagnostics[held && !emergency ? "strategy:held" : "strategy:not_better"];
            if (s.telemetry)
                s.telemetry->note(s, tag, "strategy", "goal", "deferred", held && !emergency ? "minimum_hold" : "not_better_enough", best.goal, {{"best", best.score}, {"current", now}});
            continue;
        }
        ++s.ai_diagnostics["strategy:changed:" + p.goal + ">" + best.goal];
        if (s.telemetry) s.telemetry->event(s, tag, "strategy", "goal", "executed", best.reason, best.goal + (best.target.empty() ? "" : ":" + best.target), {{"score", best.score}, {"previous", now}});
        p = {best.goal, best.target, s.today, s.today, best.score, best.reason, best.factors, p.changes + 1};
    }
}

void install_strategy(Simulation& simulation, std::shared_ptr<const StrategyRules> rules, std::shared_ptr<const MovementGraph> graph) {
    simulation.state().strategy_rules = rules;
    if (!rules || !rules->enabled || !graph) return;
    simulation.add_system("strategy", Phase::Monthly, [graph](GameState& s, Rng&) { review_plans(s, *graph); });
}

}  // namespace aeternum::sim

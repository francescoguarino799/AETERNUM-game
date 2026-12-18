#include "sim/chronicle.hpp"

#include <algorithm>
#include <climits>
#include <fstream>
#include <functional>
#include <tuple>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/date.hpp"
#include "sim/rebels.hpp"
#include "sim/simulation.hpp"
#include "sim/text_fold.hpp"
#include "sim/treaties.hpp"
#include "sim/war_peace.hpp"
#include "world/world_map.hpp"

namespace aeternum::sim {

using nlohmann::json;

namespace {

const ChronicleRules& default_rules() {
    static const ChronicleRules r;
    return r;
}

std::string pair_key(const std::string& a, const std::string& b) { return a < b ? a + "|" + b : b + "|" + a; }
std::string lower(std::string s) {
    for (char& ch : s)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return s;
}
std::string key_of(const std::string& source, std::uint64_t id) { return source + ":" + std::to_string(id); }

// --- names of the time ------------------------------------------------------------------------------------------------

// The name `tag` bore on `day`: the identity's names (each from its day), else the campaign's; "" when none is recorded.
std::string name_at(const GameState& s, const std::string& tag, int day) {
    if (tag.empty()) return {};
    if (const RebelMovement* m = movement_of_side(s, tag)) return m->name.empty() ? "ribelli" : m->name;  // a side of a revolt (ED-3.2)
    const world::Nation* n = s.campaign.nation(tag);
    if (const auto it = s.identities.find(tag); it != s.identities.end() && !it->second.names.empty()) {
        const auto& names = it->second.names;
        const StateName* chosen = nullptr;
        for (const StateName& x : names)
            if (x.from == 0 || x.from <= day) chosen = &x;
        if (chosen && chosen != &names.back()) return chosen->official.empty() ? chosen->short_name : chosen->official;
    }
    return n ? n->name : std::string();
}

void snapshot(const GameState& s, ChronicleEvent& e) {
    auto add = [&](const std::string& tag) {
        if (tag.empty()) return;
        for (const auto& [t, n] : e.names)
            if (t == tag) return;
        e.names.emplace_back(tag, name_at(s, tag, e.day));
    };
    add(e.subject);
    for (const std::string& t : e.others) add(t);
    if (e.kind == "battle" && !e.values.empty()) add(e.values[0]);
}

std::string province_name(const GameState& s, const std::string& id) {
    if (s.geography)
        if (const world::ProvinceRecord* p = s.geography->province(id); p && !p->name.empty()) return p->name;
    return "una provincia senza nome registrato";
}

std::string provinces_text(const GameState& s, const std::vector<std::string>& provinces) {
    if (provinces.empty()) return "territori";
    std::string out = province_name(s, provinces[0]);
    if (provinces.size() == 2) out += " e " + province_name(s, provinces[1]);
    else if (provinces.size() > 2) out += ", " + province_name(s, provinces[1]) + " e altre " + std::to_string(provinces.size() - 2) + " province";
    return out;
}

// --- weight ------------------------------------------------------------------------------------------------------------

void weigh(const GameState& s) {
    const ChronicleState& c = s.chronicle;
    if (!c.weights_valid || c.weights_day != s.today) {  // derived, once a day: never read by the simulation
        c.development.clear();
        c.world_development = 0;
        for (const auto& [id, p] : s.campaign.provinces) {
            const auto e = s.provinces.find(id);
            const long long dev = e != s.provinces.end() ? e->second.development : 1;
            c.world_development += dev;
            if (!p.owner.empty()) c.development[p.owner] += dev;
        }
        c.weights_day = s.today;
        c.weights_valid = true;
    }
}

// Thousandths of the world's development: held by a state today, or of a set of provinces (each once).
long long weight_permille(const GameState& s, const std::string& tag) {
    weigh(s);
    const ChronicleState& c = s.chronicle;
    const auto it = c.development.find(tag);
    return it == c.development.end() || c.world_development <= 0 ? 0 : it->second * 1000 / c.world_development;
}
long long share_permille(const GameState& s, const std::set<std::string>& provinces) {
    weigh(s);
    if (s.chronicle.world_development <= 0) return 0;
    long long dev = 0;
    for (const std::string& p : provinces) {
        if (!s.campaign.provinces.count(p)) continue;
        const auto e = s.provinces.find(p);
        dev += e != s.provinces.end() ? e->second.development : 1;
    }
    return dev * 1000 / s.chronicle.world_development;
}

bool great(const GameState& s, const std::string& tag) {
    weigh(s);
    const ChronicleState& c = s.chronicle;
    const auto it = c.development.find(tag);
    if (it == c.development.end() || c.world_development <= 0) return false;
    return it->second * 1000 >= c.world_development * chronicle_rules(s).great_power_permille;
}

int importance(const GameState& s, const std::string& category, const std::string& kind, int fallback) {
    const auto& m = chronicle_rules(s).importance;
    if (const auto it = m.find(category + ":" + kind); it != m.end()) return std::clamp(it->second, 1, 5);
    if (const auto it = m.find(kind); it != m.end()) return std::clamp(it->second, 1, 5);
    return std::clamp(fallback, 1, 5);
}

std::string provenance_of(const GameState& s, const std::string& domain_source) {
    if (s.chronicle.importing && s.chronicle.migrated_from != 0) return "migration";
    if (domain_source == "developer") return "developer";
    if (domain_source == "migration") return "migration";
    if (domain_source == "scenario") return "scenario";
    return "simulation";
}

std::uint64_t id_of_key(const GameState& s, const std::string& key) {
    const auto it = s.chronicle.by_key.find(key);
    return it == s.chronicle.by_key.end() ? 0 : it->second;
}
const ChronicleEvent* at_id(const GameState& s, std::uint64_t id) {
    return id >= 1 && id <= s.chronicle.events.size() ? &s.chronicle.events[id - 1] : nullptr;
}
std::uint64_t episode_root(const GameState& s, std::uint64_t id) {
    const ChronicleEvent* e = at_id(s, id);
    return e ? (e->episode ? e->episode : e->id) : 0;
}

// Today's event of `source` with kind `kind` between a and b (either order), newest first; 0 = none. `days_back`: also
// the days before (ED-3.7B: a peace signed between two days is seen by the observer of wars the day after).
std::uint64_t today_between(const GameState& s, const std::string& source, const std::string& kind, const std::string& a, const std::string& b, int day, int days_back = 0) {
    const auto& ev = s.chronicle.events;
    for (auto it = ev.rbegin(); it != ev.rend() && it->day >= day - days_back; ++it) {
        if (it->day > day) continue;
        if (it->source != source || (!kind.empty() && it->kind != kind)) continue;
        const std::string other = it->others.empty() ? std::string() : it->others[0];
        if ((it->subject == a && other == b) || (it->subject == b && other == a)) return it->id;
    }
    return 0;
}

std::uint64_t open_war(const GameState& s, const std::string& a, const std::string& b) {
    if (a.empty() || b.empty()) return 0;
    const auto it = s.chronicle.open_wars.find(pair_key(a, b));
    return it == s.chronicle.open_wars.end() ? 0 : it->second;
}

std::string goal_name(const std::string& g) {
    static const std::map<std::string, std::string> names{
        {"change_government", "cambio di governo"}, {"claim", "rivendicazione"}, {"defend_ally", "difesa di un alleato"},
        {"dynastic", "pretesa dinastica"}, {"independence", "indipendenza"}, {"keep", "conservare territori"},
        {"liberate", "liberazione"}, {"overthrow_regime", "rovesciare il regime"}, {"ransom", "riscatto"},
        {"reconquest", "riconquista"}, {"reform_regime", "riforma del regime"}, {"reparations", "riparazioni"},
        {"status_quo", "status quo"}, {"territory", "conquista territoriale"}, {"unstated", "non dichiarato"}, {"vassalize", "vassallaggio"}};
    const auto it = names.find(g);
    return it == names.end() ? "non registrato" : it->second;
}

void alias(GameState& s, const std::string& key, std::uint64_t id) {
    if (id) s.chronicle.by_key.emplace(key, id);
}

void index_one(GameState& s, std::size_t pos) {
    ChronicleState& c = s.chronicle;
    const ChronicleEvent& e = c.events[pos];
    const auto p = static_cast<std::uint32_t>(pos);
    if (!e.source.empty() && e.source_id != 0) c.by_key.emplace(key_of(e.source, e.source_id), e.id);
    std::set<std::string> tags;
    if (!e.subject.empty()) tags.insert(e.subject);
    for (const std::string& t : e.others)
        if (!t.empty()) tags.insert(t);
    for (const std::string& t : tags) c.by_state[t].push_back(p);
    for (const std::string& q : e.provinces) c.by_province[q].push_back(p);
    if (!e.dynasty.empty()) c.by_dynasty[e.dynasty].push_back(p);
    if (e.war) c.by_war[e.war].push_back(p);
    if (e.treaty) c.by_treaty[e.treaty].push_back(p);
    if (e.episode) c.by_episode[e.episode].push_back(p);
    for (const std::uint64_t r : e.related) c.by_related[r].push_back(p);
    std::string text = chronicle_title(s, e);
    for (const auto& [t, n] : e.names) text += " " + n;
    for (const std::string& q : e.provinces) text += " " + province_name(s, q);
    if (!e.dynasty.empty())
        if (const auto d = s.dynasties.find(e.dynasty); d != s.dynasties.end()) text += " " + d->second.name;
    text += " " + chronicle_category_name(e.category) + " " + e.cause;
    if (c.search.size() <= pos) c.search.resize(pos + 1);
    c.search[pos] = fold_text(text);  // ED-3.7B: without case and accents, in the index only
}

std::string join(const std::vector<std::string>& v, const std::string& sep) {
    std::string out;
    for (const std::string& x : v) out += (out.empty() ? "" : sep) + x;
    return out;
}

}  // namespace

// --- rules ---------------------------------------------------------------------------------------------------------------

ChronicleRules load_chronicle_rules(const std::filesystem::path& file, geo::IssueLog& log) {
    ChronicleRules r;
    std::ifstream in(file);
    if (!in) {
        log.warn("chronicle.missing", file.generic_string() + ": file mancante, regole predefinite della cronologia");
        return r;
    }
    try {
        const json j = json::parse(in);
        r.battle_min_men = j.value("battle_min_men", r.battle_min_men);
        r.battle_great_men = j.value("battle_great_men", r.battle_great_men);
        r.great_power_permille = j.value("great_power_permille", r.great_power_permille);
        r.major_cession_provinces = j.value("major_cession_provinces", r.major_cession_provinces);
        r.world_war_states = j.value("world_war_states", r.world_war_states);
        r.major_transfer_permille = j.value("major_transfer_permille", r.major_transfer_permille);
        r.epochal_transfer_permille = j.value("epochal_transfer_permille", r.epochal_transfer_permille);
        r.major_state_permille = j.value("major_state_permille", r.major_state_permille);
        r.epochal_state_permille = j.value("epochal_state_permille", r.epochal_state_permille);
        r.great_war_states = j.value("great_war_states", r.great_war_states);
        r.long_war_years = j.value("long_war_years", r.long_war_years);
        r.record_occupations = j.value("record_occupations", r.record_occupations);
        if (j.contains("importance"))
            for (const auto& [k, v] : j.at("importance").items()) r.importance[k] = v.get<int>();
    } catch (const std::exception& e) {
        log.error("chronicle.parse", file.generic_string() + ": " + e.what());
    }
    return r;
}

const ChronicleRules& chronicle_rules(const GameState& s) { return s.chronicle.rules ? *s.chronicle.rules : default_rules(); }

// --- recording ------------------------------------------------------------------------------------------------------------

std::uint64_t publish(GameState& s, ChronicleEvent e) {
    ChronicleState& c = s.chronicle;
    if (!c.built && !c.importing) return 0;
    if (!c.indexed) index_chronicle(s);
    if (!e.source.empty() && e.source_id != 0)
        if (const std::uint64_t id = id_of_key(s, key_of(e.source, e.source_id))) return id;
    e.id = c.next_id++;
    if (e.provenance.empty()) e.provenance = "simulation";
    if (c.importing && c.migrated_from != 0 && e.provenance != "scenario") {
        e.provenance = "migration";
        if (e.reference.empty()) e.reference = "registro «" + e.source + "», ricostruito dal formato " + std::to_string(c.migrated_from);
    }
    if (e.reliability.empty())
        e.reliability = e.provenance == "scenario" ? "unverified" : e.provenance == "migration" ? "migrated" : "simulated";
    std::sort(e.provinces.begin(), e.provinces.end());
    e.provinces.erase(std::unique(e.provinces.begin(), e.provinces.end()), e.provinces.end());
    if (e.kind == "war_declared" || e.kind == "war_at_start" || e.kind == "war_in_progress") e.war = e.id;
    snapshot(s, e);
    c.events.push_back(std::move(e));
    index_one(s, c.events.size() - 1);
    return c.events.back().id;
}

void chronicle_political(GameState& s, const PoliticalEvent& p) {
    if (!s.chronicle.built && !s.chronicle.importing) return;
    static const std::set<std::string> dynasty_kinds{"succession", "dynasty_extinct"};
    static const std::set<std::string> politics_kinds{"government", "regime", "rename", "ideology", "institution", "negotiation", "concession", "repression", "amnesty", "autonomy", "arrest"};
    static const std::set<std::string> society_kinds{"movement_founded", "movement_spread", "movement_lost_support", "movement_merged", "movement_split", "movement_ended", "movement_reactivated"};
    static const std::set<std::string> war_kinds{"insurrection", "rebel_army", "civil_war", "stalemate", "government_victory", "rebel_victory", "compromise", "independence_war", "province_taken", "province_retaken"};
    ChronicleEvent e;
    e.day = p.day;
    e.kind = p.kind;
    e.category = dynasty_kinds.count(p.kind) ? "dynasty" : politics_kinds.count(p.kind) ? "politics" : society_kinds.count(p.kind) ? "society"
               : war_kinds.count(p.kind) ? "war" : p.kind == "rebel_battle" ? "military" : (p.kind == "recognition" || p.kind == "recognition_refused") ? "diplomacy"
               : p.kind == "capital_moved" ? "territory" : "states";
    e.subject = p.state;
    if (!p.predecessor.empty()) e.others.push_back(p.predecessor);
    for (const std::string& t : p.successors) e.others.push_back(t);
    e.provinces = p.provinces;
    if (!p.province.empty()) e.provinces.push_back(p.province);
    e.dynasty = !p.dynasty_after.empty() ? p.dynasty_after : p.dynasty_before;
    if (!dynasty_kinds.count(p.kind) && p.kind != "regime") e.dynasty.clear();
    e.cause = p.cause;
    e.detail = join(p.consequences, "; ");
    e.source = "political";
    e.source_id = p.id;
    e.provenance = provenance_of(s, "simulation");
    // Values the title reads: names of the rulers and of the state, capitals.
    auto ruler = [&](std::uint64_t id) {
        const auto it = s.characters.find(id);
        return it == s.characters.end() ? std::string() : it->second.name;
    };
    auto dynasty = [&](const std::string& id) {
        const auto it = s.dynasties.find(id);
        return it == s.dynasties.end() ? std::string() : it->second.name;
    };
    e.values = {ruler(p.ruler_before), ruler(p.ruler_after), dynasty(p.dynasty_before), dynasty(p.dynasty_after), p.name_before, p.name_after,
                p.capital_before.empty() ? std::string() : province_name(s, p.capital_before), p.capital_after.empty() ? std::string() : province_name(s, p.capital_after)};
    int imp = kNormal;
    const bool big = great(s, p.state) || (!p.predecessor.empty() && great(s, p.predecessor));
    if (p.kind == "government" || p.kind == "institution" || society_kinds.count(p.kind) || p.kind == "arrest" || p.kind == "rebel_battle") imp = kMinor;
    if (p.kind == "regime" || p.kind == "civil_war" || p.kind == "rebel_victory" || p.kind == "state_founded" || p.kind == "independence" ||
        p.kind == "secession" || p.kind == "restoration" || p.kind == "exile" || p.kind == "state_dissolved" || p.kind == "unification" || p.kind == "annexation" || p.kind == "absorbed")
        imp = kImportant;
    // ED-3.7B: the end of a dynasty weighs by its state: important from major_state_permille (a great power: major).
    if (p.kind == "dynasty_extinct" && weight_permille(s, p.state) >= chronicle_rules(s).major_state_permille) imp = kImportant;
    if (big && imp >= kNormal) ++imp;
    if (p.kind == "succession" && big) imp = kImportant;
    // ED-3.7B: a state born or ended weighs by its size: the provinces concerned, or the state founded or unified today.
    static const std::set<std::string> founding{"state_founded", "independence", "secession", "restoration", "unification"};
    static const std::set<std::string> ending{"state_dissolved", "annexation", "absorbed"};
    if (founding.count(p.kind) || ending.count(p.kind)) {
        long long w = share_permille(s, std::set<std::string>(p.provinces.begin(), p.provinces.end()));
        if (founding.count(p.kind)) w = std::max(w, weight_permille(s, p.state));
        const ChronicleRules& r = chronicle_rules(s);
        if (w >= r.epochal_state_permille) imp = kEpochal;
        else if (w >= r.major_state_permille) imp = std::max<int>(imp, kMajor);
    }
    e.importance = importance(s, e.category, e.kind, imp);
    // Episodes: the conflict of a revolt, else its movement; a founding is the root of its own.
    std::string group;
    if (p.conflict) group = "conflict:" + std::to_string(p.conflict);
    else if (p.movement) group = "movement:" + std::to_string(p.movement);
    if (!group.empty())
        if (const std::uint64_t root = id_of_key(s, group)) e.episode = episode_root(s, root);
    const std::uint64_t id = publish(s, std::move(e));
    if (!group.empty()) alias(s, group, id);
}

void chronicle_territorial(GameState& s, const TerritorialEvent& t) {
    if (!s.chronicle.built && !s.chronicle.importing) return;
    static const std::set<std::string> minor{"occupation", "liberation", "rebel_control", "control_returned", "rebel_withdrawal"};
    if (minor.count(t.kind) && !chronicle_rules(s).record_occupations) return;
    // A capital moved by a political event is that event: one fact, two registries.
    if (t.political_event && t.changes.empty() && t.kind == "capital_moved") {
        const std::uint64_t pe = id_of_key(s, key_of("political", t.political_event));
        if (const ChronicleEvent* x = at_id(s, pe); x && x->kind == "capital_moved") {
            alias(s, key_of("territorial", t.id), pe);
            return;
        }
    }
    ChronicleEvent e;
    e.day = t.day;
    e.category = "territory";
    e.kind = t.kind;
    e.subject = t.state;
    if (!t.recipient.empty() && t.recipient != t.state) e.others.push_back(t.recipient);
    for (const TerritorialChange& ch : t.changes) {
        e.provinces.push_back(ch.province);
        e.values.push_back(ch.province + "|" + ch.owner_before + "|" + ch.owner_after + "|" + ch.controller_before + "|" + ch.controller_after);
        // An occupation names the occupier only in the change.
        if (e.others.empty() && !ch.controller_after.empty() && ch.controller_after != e.subject) e.others.push_back(ch.controller_after);
        if (e.subject.empty()) e.subject = !ch.owner_before.empty() ? ch.owner_before : ch.owner_after;
    }
    if (!t.capital_before.empty() || !t.capital_after.empty())
        e.values.push_back("capital|" + (t.capital_before.empty() ? std::string() : province_name(s, t.capital_before)) + "|" +
                           (t.capital_after.empty() ? std::string() : province_name(s, t.capital_after)));
    e.cause = t.cause;
    e.detail = t.treaty;
    e.source = "territorial";
    e.source_id = t.id;
    e.provenance = provenance_of(s, t.source);
    if (t.political_event)
        if (const std::uint64_t pe = id_of_key(s, key_of("political", t.political_event))) {
            e.episode = episode_root(s, pe);
            e.related.push_back(pe);
        }
    const std::string other = e.others.empty() ? std::string() : e.others[0];
    e.war = open_war(s, e.subject, other);
    if (e.war && !e.episode) e.episode = e.war;
    if (!t.treaty.empty())
        if (const std::uint64_t tr = today_between(s, "treaty", "peace_signed", e.subject, other, t.day)) {
            e.related.push_back(tr);
            e.treaty = at_id(s, tr)->treaty;
        }
    int imp = minor.count(t.kind) ? kMinor : kNormal;
    if (t.kind == "cession" && static_cast<int>(t.changes.size()) >= chronicle_rules(s).major_cession_provinces) imp = kImportant;
    if (t.kind == "annexation" || t.kind == "unification" || t.kind == "fragmentation") imp = kImportant;
    if (t.kind == "occupation" && !t.capital_before.empty()) imp = kNormal;
    {  // ED-3.7B: the provinces that change owner, by their weight in the world
        std::set<std::string> moved;
        for (const TerritorialChange& ch : t.changes)
            if (ch.owner_before != ch.owner_after) moved.insert(ch.province);
        const ChronicleRules& r = chronicle_rules(s);
        const long long w = share_permille(s, moved);
        if (w >= r.epochal_transfer_permille) imp = kEpochal;
        else if (w >= r.major_transfer_permille) imp = std::max<int>(imp, kMajor);
    }
    e.importance = importance(s, e.category, e.kind, imp);
    (void)publish(s, std::move(e));
}

void chronicle_treaty_signed(GameState& s, const Treaty& t) {
    if (!s.chronicle.built && !s.chronicle.importing) return;
    if (t.source == "scenario" || t.source == "migration") return;  // the scenario's are in the bootstrap; a migrated one has no known signing
    ChronicleEvent e;
    e.day = t.since;
    e.category = "diplomacy";
    e.kind = t.type + "_signed";
    e.subject = t.a;
    e.others = {t.b};
    e.treaty = t.id;
    for (const TreatyClause& c : t.clauses)
        for (const std::string& p : c.provinces) e.provinces.push_back(p);
    std::vector<std::string> clauses;
    for (const TreatyClause& c : t.clauses) clauses.push_back(clause_name(c.kind));
    e.detail = join(clauses, ", ");
    e.cause = t.cause;
    e.source = "treaty";
    e.source_id = t.id;
    e.provenance = (!s.player.empty() && (t.a == s.player || t.b == s.player)) ? "player" : provenance_of(s, "simulation");
    if (s.chronicle.importing && s.chronicle.migrated_from != 0) e.provenance = "migration";
    e.war = open_war(s, t.a, t.b);
    if (e.war) e.episode = e.war;
    int imp = kNormal;
    if (t.type == "military_access" || t.type == "trade_exemption" || t.type == "tariff_reduction") imp = kMinor;
    if (t.type == "peace") imp = e.provinces.empty() ? kNormal : kImportant;
    if ((t.type == "alliance" || t.type == "peace") && great(s, t.a) && great(s, t.b)) ++imp;
    // ED-3.7B: a peace that moves a large territory is major; the territory itself is weighed in its cessions.
    if (t.type == "peace" && share_permille(s, std::set<std::string>(e.provinces.begin(), e.provinces.end())) >= chronicle_rules(s).major_transfer_permille) imp = std::max<int>(imp, kMajor);
    e.importance = importance(s, e.category, e.kind, std::min<int>(imp, kMajor));
    // The cessions of the same peace, recorded a moment before.
    if (t.type == "peace")
        for (auto it = s.chronicle.events.rbegin(); it != s.chronicle.events.rend() && it->day == t.since; ++it)
            if (it->source == "territorial" && !it->detail.empty()) {
                const std::string other = it->others.empty() ? std::string() : it->others[0];
                if ((it->subject == t.a && other == t.b) || (it->subject == t.b && other == t.a)) e.related.push_back(it->id);
            }
    (void)publish(s, std::move(e));
}

void chronicle_treaty_ended(GameState& s, const Treaty& t) {
    if (!s.chronicle.built && !s.chronicle.importing) return;
    ChronicleEvent e;
    e.day = t.ended;
    e.category = "diplomacy";
    e.kind = t.type + "_" + t.status;
    e.subject = t.a;
    e.others = {t.b};
    e.treaty = t.id;
    e.cause = t.end_reason;
    e.source = "treaty_end";
    e.source_id = t.id;
    e.provenance = provenance_of(s, "simulation");
    if (const std::uint64_t signed_id = id_of_key(s, key_of("treaty", t.id))) {
        e.related.push_back(signed_id);
        e.episode = episode_root(s, signed_id);
    }
    int imp = kMinor;
    if (t.status == "violated") imp = kImportant;
    else if (t.type == "alliance" && t.status != "expired") imp = kNormal;
    e.importance = importance(s, e.category, e.kind, imp);
    (void)publish(s, std::move(e));
}

void chronicle_violation(GameState& s, const TreatyViolation& v) {
    if (!s.chronicle.built && !s.chronicle.importing) return;
    ChronicleEvent e;
    e.day = v.day;
    e.category = "diplomacy";
    e.kind = "violation";
    e.subject = v.by;
    e.others = {v.against};
    e.treaty = v.treaty;
    e.cause = v.event;
    e.detail = clause_name(v.clause) + (v.consequences.empty() ? "" : "; " + join(v.consequences, "; "));
    e.values = {v.treaty_type};
    e.source = "violation";
    e.source_id = v.id;
    e.provenance = provenance_of(s, "simulation");
    if (const std::uint64_t signed_id = id_of_key(s, key_of("treaty", v.treaty))) e.related.push_back(signed_id);
    e.war = open_war(s, v.by, v.against);
    e.importance = importance(s, e.category, e.kind, kImportant);
    (void)publish(s, std::move(e));
}

void chronicle_recognition(GameState& s, const RecognitionRecord& r) {
    if (!s.chronicle.built && !s.chronicle.importing) return;
    if (r.political_event)  // the judgement of ED-3.3 is already its political event
        if (const std::uint64_t pe = id_of_key(s, key_of("political", r.political_event))) {
            alias(s, key_of("recognition", r.id), pe);
            return;
        }
    ChronicleEvent e;
    e.day = r.day;
    e.category = "diplomacy";
    e.kind = "recognition_" + r.kind;
    e.subject = r.by;
    e.others = {r.of};
    e.treaty = r.treaty;
    e.cause = r.cause;
    e.source = "recognition";
    e.source_id = r.id;
    e.provenance = r.source == "player" ? "player" : provenance_of(s, r.source);
    e.importance = importance(s, e.category, e.kind, r.kind == "requested" ? kMinor : kNormal);
    (void)publish(s, std::move(e));
}

void chronicle_heraldry(GameState& s, const HeraldicVersion& v) {
    if (!s.chronicle.built && !s.chronicle.importing) return;
    if (v.initial) return;  // in use at the start: the bootstrap
    ChronicleEvent e;
    e.day = v.adopted;
    e.category = "heraldry";
    e.kind = "heraldry_" + (v.change.empty() ? std::string("new_emblem") : v.change);
    e.subject = v.state;
    e.dynasty = v.dynasty;
    e.cause = v.cause;
    static const std::map<std::string, std::string> provenance{{"historical", "stemma storico del registro"}, {"reconstruction", "ricostruzione"}, {"generated", "immagine generata con AI"},
        {"original", "composizione originale del gioco"}, {"provisional", "simbolo provvisorio"}, {"derived", "derivato da uno stemma precedente"},
        {"restored", "stemma ripreso"}};
    const auto pv = provenance.find(v.provenance);
    e.detail = pv == provenance.end() ? std::string() : pv->second;
    if (!v.asset.empty()) e.reference = "registro araldico, voce " + v.asset;
    e.source = "heraldry";
    e.source_id = v.id;
    e.provenance = provenance_of(s, "simulation");
    if (v.event)
        if (const std::uint64_t pe = id_of_key(s, key_of("political", v.event))) {
            e.related.push_back(pe);
            e.episode = episode_root(s, pe);
        }
    const bool notable = v.change == "founding" || v.change == "restoration" || v.change == "unification" || v.change == "new_emblem";
    e.importance = importance(s, e.category, e.kind, notable ? kNormal : kMinor);
    (void)publish(s, std::move(e));
}

void chronicle_battle(GameState& s, const Battle& b, bool attacker_won, int attacker_men, int defender_men) {
    if (!s.chronicle.built) return;
    const ChronicleRules& r = chronicle_rules(s);
    if (attacker_men + defender_men < r.battle_min_men) return;  // a skirmish is not history
    ChronicleEvent e;
    e.day = s.today;
    e.category = "military";
    e.kind = "battle";
    e.subject = b.attacker;
    e.others = {b.defender};
    e.provinces = {b.province};
    e.values = {attacker_won ? b.attacker : b.defender, std::to_string(attacker_men), std::to_string(defender_men), std::to_string(b.attacker_losses),
                std::to_string(b.defender_losses), std::to_string(b.days)};
    e.source = "battle";
    e.source_id = b.id;
    e.war = open_war(s, b.attacker, b.defender);
    e.episode = e.war;
    e.importance = importance(s, e.category, e.kind, attacker_men + defender_men >= r.battle_great_men ? kImportant : kNormal);
    (void)publish(s, std::move(e));
}

void chronicle_crisis(GameState& s, const Crisis& c, bool ended) {
    if (!s.chronicle.built && !s.chronicle.importing) return;
    ChronicleEvent e;
    e.day = ended ? c.ended : c.started;
    e.category = "economy";
    e.kind = "crisis_" + c.kind + (ended ? "_end" : "");
    if (c.subject.rfind("state:", 0) == 0) e.subject = c.subject.substr(6);
    e.cause = c.cause;
    e.source = ended ? "crisis_end" : "crisis";
    e.source_id = c.id;
    e.provenance = provenance_of(s, "simulation");
    if (ended)
        if (const std::uint64_t first = id_of_key(s, key_of("crisis", c.id))) {
            e.related.push_back(first);
            e.episode = episode_root(s, first);
        }
    e.importance = importance(s, e.category, e.kind, e.subject.empty() ? kMinor : (c.kind == "financial" && !ended ? kNormal : kMinor));
    if (!e.subject.empty() && c.stage == "insolvent" && !ended) e.importance = importance(s, e.category, e.kind, kImportant);
    (void)publish(s, std::move(e));
}

// ED-3.7B: the importance of a war's end, by the whole episode: the states in it, how long it lasted, the provinces that
// changed owner in it (each once). Its parts keep their own importance; the end is never epochal by them (the territory
// is weighed in its cessions, the world war when it is joined).
int war_scope(const GameState& s, std::uint64_t root, int start_importance) {
    const ChronicleState& c = s.chronicle;
    const ChronicleRules& r = chronicle_rules(s);
    std::set<std::string> sides, moved;
    int first = s.today;
    if (const auto it = c.by_war.find(root); it != c.by_war.end())
        for (const std::uint32_t pos : it->second) {
            const ChronicleEvent& x = c.events[pos];
            first = std::min(first, x.day);
            if (x.category == "war" || x.category == "military") {
                if (!x.subject.empty()) sides.insert(x.subject);
                for (const std::string& t : x.others) sides.insert(t);
            }
            if (x.category == "territory")
                for (const std::string& v : x.values) {
                    const auto a = v.find('|'), b = a == std::string::npos ? a : v.find('|', a + 1), d = b == std::string::npos ? b : v.find('|', b + 1);
                    if (d != std::string::npos && v.compare(a + 1, b - a - 1, v, b + 1, d - b - 1) != 0) moved.insert(v.substr(0, a));
                }
        }
    int imp = start_importance;
    if (static_cast<int>(sides.size()) >= r.great_war_states) imp = std::max<int>(imp, kImportant);
    if ((s.today - first) >= r.long_war_years * 365) imp = std::min<int>(imp + 1, std::max<int>(imp, kMajor));
    if (share_permille(s, moved) >= r.major_transfer_permille) imp = std::max<int>(imp, kMajor);
    if (static_cast<int>(sides.size()) >= r.world_war_states) imp = std::max<int>(imp, kMajor);  // epochal when it was joined
    return std::min<int>(imp, kMajor);
}

void observe_wars(GameState& s) {
    ChronicleState& c = s.chronicle;
    if (!c.built) return;
    std::map<std::string, std::pair<std::string, std::string>> now;
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == "war") now.emplace(pair_key(r.a, r.b), std::make_pair(r.a, r.b));
    for (auto it = c.open_wars.begin(); it != c.open_wars.end();) {
        if (now.count(it->first)) {
            ++it;
            continue;
        }
        const std::uint64_t root = it->second;
        const std::string a = it->first.substr(0, it->first.find('|')), b = it->first.substr(it->first.find('|') + 1);
        ChronicleEvent e;
        e.day = s.today;
        e.category = "war";
        e.kind = "war_ended";
        e.subject = a;
        e.others = {b};
        e.war = root;
        e.episode = episode_root(s, root);
        e.source = "war_end";
        e.related.push_back(root);
        if (const std::uint64_t peace = today_between(s, "treaty", "peace_signed", a, b, s.today, 1)) {
            e.related.push_back(peace);
            e.treaty = at_id(s, peace)->treaty;
            e.cause = "trattato di pace";
        } else {
            auto dissolved = [&](const std::string& t) {
                const auto id = s.identities.find(t);
                return id != s.identities.end() && id->second.dissolved != 0;
            };
            e.cause = dissolved(a) || dissolved(b) ? "uno dei due Stati si è dissolto" : "fine senza trattato registrato (pace bianca o resa)";
        }
        const ChronicleEvent* start = at_id(s, root);
        // The scope of the episode is counted once: at the end of its last pair (the others end as they began).
        bool last = true;
        for (const auto& [ok, oid] : c.open_wars)
            if (ok != it->first && oid == root) last = false;
        const int begun = start ? start->importance : kNormal;
        e.importance = importance(s, e.category, e.kind, last ? war_scope(s, root, begun) : begun);
        (void)publish(s, std::move(e));
        it = c.open_wars.erase(it);
    }
    std::set<std::string> allied;  // "A|B" of alliances
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == "alliance") allied.insert(pair_key(r.a, r.b));
    for (const auto& [k, ab] : now) {
        if (c.open_wars.count(k)) continue;
        const auto& [a, b] = ab;
        // Joins an open war when it fights the enemy of an ally, or a war declared the same day that shares a side.
        std::uint64_t root = 0;
        std::string joiner = a, against = b;
        for (const auto& [ok, oid] : c.open_wars) {
            const std::string p = ok.substr(0, ok.find('|')), q = ok.substr(ok.find('|') + 1);
            const ChronicleEvent* w = at_id(s, oid);
            const bool same_day = w && w->day == s.today;
            for (const auto& [x, y] : {std::make_pair(a, b), std::make_pair(b, a)}) {
                // x joins against y: y is already at war with z (p or q) and x is z's ally, or the war is today's.
                const std::string z = y == p ? q : y == q ? p : std::string();
                if (z.empty()) continue;
                if (allied.count(pair_key(x, z)) || same_day) {
                    root = episode_root(s, oid);
                    joiner = x;
                    against = y;
                    break;
                }
            }
            if (root) break;
        }
        ChronicleEvent e;
        e.day = s.today;
        e.category = "war";
        e.source = "war";
        if (root) {
            e.kind = "war_joined";
            e.subject = joiner;
            e.others = {against};
            e.war = root;
            e.episode = root;
            std::set<std::string> sides;
            for (const std::uint32_t pos : c.by_war[root]) {
                sides.insert(c.events[pos].subject);
                for (const std::string& t : c.events[pos].others) sides.insert(t);
            }
            sides.insert(joiner);
            const bool world_war = static_cast<int>(sides.size()) == chronicle_rules(s).world_war_states;
            e.importance = importance(s, e.category, e.kind, world_war ? kEpochal : (great(s, joiner) ? kImportant : kNormal));
            if (world_war) e.detail = "la guerra coinvolge ora " + std::to_string(sides.size()) + " Stati";
        } else {
            e.kind = "war_declared";
            e.subject = a;
            e.others = {b};
            const int g = (great(s, a) ? 1 : 0) + (great(s, b) ? 1 : 0);
            e.importance = importance(s, e.category, e.kind, kNormal + g);
            e.provenance = (!s.player.empty() && a == s.player) ? "player" : "simulation";
        }
        if (const WarRecord* w = war_record(s, a, b)) {
            e.values = {w->goal, w->for_state};
            e.cause = "obiettivo: " + goal_name(w->goal);
            if (!w->for_state.empty()) e.others.push_back(w->for_state);
            e.provinces = w->provinces;
        }
        const std::uint64_t id = publish(s, std::move(e));
        c.open_wars[k] = root ? root : id;
    }
    // ED-3.7B: a war declared and ended before the observer looked (the same day, or between two days and the next) never
    // appears in the relations it reads. The declarations are in the diplomatic history (saved): one with no war in the
    // chronicle since its day is told now, declared and ended.
    for (auto it = s.diplomatic_history.rbegin(); it != s.diplomatic_history.rend() && it->day >= s.today - 1; ++it) {
        if (it->kind != "war" || it->a == it->b) continue;
        const std::string k = pair_key(it->a, it->b);
        if (now.count(k) || c.open_wars.count(k)) continue;
        bool told = false;
        if (const auto bs = c.by_state.find(it->a); bs != c.by_state.end())
            for (auto p = bs->second.rbegin(); p != bs->second.rend() && c.events[*p].day >= it->day && !told; ++p) {
                const ChronicleEvent& x = c.events[*p];
                told = x.category == "war" && (x.kind == "war_declared" || x.kind == "war_joined") &&
                       ((x.subject == it->a && std::find(x.others.begin(), x.others.end(), it->b) != x.others.end()) ||
                        (x.subject == it->b && std::find(x.others.begin(), x.others.end(), it->a) != x.others.end()));
            }
        if (told) continue;
        ChronicleEvent d;
        d.day = s.today;
        d.category = "war";
        d.kind = "war_declared";
        d.source = "war";
        d.subject = it->a;
        d.others = {it->b};
        d.detail = it->text;
        d.importance = importance(s, d.category, d.kind, kNormal + (great(s, it->a) ? 1 : 0) + (great(s, it->b) ? 1 : 0));
        d.provenance = (!s.player.empty() && it->a == s.player) ? "player" : "simulation";
        const std::uint64_t root = publish(s, std::move(d));
        ChronicleEvent e;
        e.day = s.today;
        e.category = "war";
        e.kind = "war_ended";
        e.source = "war_end";
        e.subject = it->a;
        e.others = {it->b};
        e.war = root;
        e.episode = root;
        e.related = {root};
        e.cause = "aperta e chiusa prima dell'osservazione del giorno";
        if (const std::uint64_t peace = today_between(s, "treaty", "peace_signed", it->a, it->b, s.today, 1)) {
            e.related.push_back(peace);
            e.treaty = at_id(s, peace)->treaty;
            e.cause = "trattato di pace";
        }
        e.importance = at_id(s, root)->importance;
        (void)publish(s, std::move(e));
    }
}

// --- build -----------------------------------------------------------------------------------------------------------------

void index_chronicle(GameState& s) {
    ChronicleState& c = s.chronicle;
    std::map<std::string, std::uint64_t> aliases;  // keys that point at another source's event (kept across a rebuild)
    for (const auto& [k, id] : c.by_key) {
        const ChronicleEvent* e = at_id(s, id);
        if (!e || key_of(e->source, e->source_id) != k) aliases.emplace(k, id);
    }
    c.by_key.clear();
    c.by_state.clear();
    c.by_province.clear();
    c.by_dynasty.clear();
    c.by_war.clear();
    c.by_treaty.clear();
    c.by_episode.clear();
    c.by_related.clear();
    c.search.assign(c.events.size(), {});
    for (std::size_t i = 0; i < c.events.size(); ++i) index_one(s, i);
    for (const auto& [k, id] : aliases) c.by_key.emplace(k, id);
    c.indexed = true;
    // Groups and aliases recorded only in the derived index, found again from the events.
    for (const ChronicleEvent& e : c.events) {
        if (e.source != "political") continue;
        const auto p = std::find_if(s.political_events.begin(), s.political_events.end(), [&](const PoliticalEvent& x) { return x.id == e.source_id; });
        if (p == s.political_events.end()) continue;
        if (p->conflict) c.by_key.emplace("conflict:" + std::to_string(p->conflict), e.id);
        else if (p->movement) c.by_key.emplace("movement:" + std::to_string(p->movement), e.id);
    }
    for (const RecognitionRecord& r : s.diplomacy.recognitions)
        if (r.political_event)
            if (const std::uint64_t pe = id_of_key(s, key_of("political", r.political_event))) c.by_key.emplace(key_of("recognition", r.id), pe);
    for (const TerritorialEvent& t : s.territory.events)
        if (t.political_event && t.changes.empty() && t.kind == "capital_moved")
            if (const std::uint64_t pe = id_of_key(s, key_of("political", t.political_event))) c.by_key.emplace(key_of("territorial", t.id), pe);
}

void build_chronicle(GameState& s, int migrated_from) {
    ChronicleState& c = s.chronicle;
    if (c.built) {
        index_chronicle(s);
        return;
    }
    c.migrated_from = migrated_from;
    c.importing = true;
    const bool migrated = migrated_from != 0;
    // 1. The situation of the scenario: a summary, never a founding.
    int landed = 0, provinces = 0, rulers = 0;
    std::set<std::string> holders;
    for (const auto& [id, p] : s.campaign.provinces)
        if (!p.owner.empty()) {
            ++provinces;
            holders.insert(p.owner);
        }
    landed = static_cast<int>(holders.size());
    for (const world::Nation& n : s.campaign.nations) rulers += n.ruler.empty() ? 0 : 1;
    ChronicleEvent boot;
    boot.day = s.start_day;
    boot.category = "states";
    boot.kind = "campaign_start";
    boot.importance = kMajor;
    boot.source = "scenario";
    boot.source_id = 1;
    boot.provenance = "scenario";
    boot.reliability = migrated ? "incomplete" : "unverified";
    boot.reference = "scenario «" + s.scenario + "» (data/campaigns): dati in bozza, fonti elencate in data/provenance, non verificate affermazione per affermazione";
    if (migrated)
        boot.detail = "partita ripresa da un salvataggio del formato " + std::to_string(migrated_from) + " il " + format_iso(from_serial(s.today)) +
                      ": la situazione iniziale non è ricostruita, vale quella dello scenario";
    else
        boot.detail = std::to_string(landed) + " Stati con territorio, " + std::to_string(provinces) + " province attribuite, " + std::to_string(rulers) +
                      " sovrani o capi indicati dallo scenario";
    const std::uint64_t root = publish(s, std::move(boot));
    if (!migrated) {
        for (const world::Nation& n : s.campaign.nations) {
            if (!holders.count(n.tag)) continue;
            ChronicleEvent e;
            e.day = s.start_day;
            e.category = "states";
            e.kind = "initial_state";
            e.importance = kMinor;
            e.subject = n.tag;
            e.episode = root;
            e.source = "scenario";
            e.provenance = "scenario";
            int count = 0;
            for (const auto& [id, p] : s.campaign.provinces) count += p.owner == n.tag ? 1 : 0;
            e.values = {n.capital.empty() ? std::string() : (n.capital_name.empty() ? province_name(s, n.capital) : n.capital_name), n.ruler, std::to_string(count)};
            e.reference = n.entity_id.empty() ? std::string() : "dataset storico, entità " + n.entity_id;
            (void)publish(s, std::move(e));
        }
        for (const Treaty& t : s.treaties)
            if (t.source == "scenario" && t.type == "alliance") {
                ChronicleEvent e;
                e.day = s.start_day;
                e.category = "diplomacy";
                e.kind = "alliance_at_start";
                e.subject = t.a;
                e.others = {t.b};
                e.treaty = t.id;
                e.episode = root;
                e.source = "scenario";
                e.provenance = "scenario";
                (void)publish(s, std::move(e));
            }
    }
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == "war" && !c.open_wars.count(pair_key(r.a, r.b))) {
            ChronicleEvent e;
            e.day = s.start_day;
            e.category = "war";
            e.kind = migrated ? "war_in_progress" : "war_at_start";
            e.subject = r.a;
            e.others = {r.b};
            e.episode = migrated ? 0 : root;
            e.source = migrated ? "war" : "scenario";
            e.provenance = migrated ? "migration" : "scenario";
            e.importance = kNormal;
            if (const WarRecord* w = war_record(s, r.a, r.b)) {
                e.cause = "obiettivo: " + goal_name(w->goal);
                if (migrated && w->start != 0) e.detail = "iniziata il " + format_iso(from_serial(w->start)) + " (dal registro delle guerre in corso)";
            }
            if (migrated) e.day = s.today;
            c.open_wars[pair_key(r.a, r.b)] = publish(s, std::move(e));
        }
    // 2. The registries that exist, in the order of their days (a new campaign has almost none).
    struct Item {
        int day, rank;
        std::uint64_t id;
        std::function<void()> run;
    };
    std::vector<Item> items;
    for (const PoliticalEvent& p : s.political_events) items.push_back({p.day, 0, p.id, [&s, &p] { chronicle_political(s, p); }});
    for (const TerritorialEvent& t : s.territory.events) items.push_back({t.day, 1, t.id, [&s, &t] { chronicle_territorial(s, t); }});
    for (const Treaty& t : s.treaties) items.push_back({t.since, 2, t.id, [&s, &t] { chronicle_treaty_signed(s, t); }});
    for (const Treaty& t : s.diplomacy.archive) {
        items.push_back({t.since, 2, t.id, [&s, &t] { chronicle_treaty_signed(s, t); }});
        items.push_back({t.ended, 6, t.id, [&s, &t] { chronicle_treaty_ended(s, t); }});
    }
    for (const RecognitionRecord& r : s.diplomacy.recognitions) items.push_back({r.day, 3, r.id, [&s, &r] { chronicle_recognition(s, r); }});
    for (const auto& [id, v] : s.heraldry.versions) items.push_back({v.adopted, 4, v.id, [&s, &v] { chronicle_heraldry(s, v); }});
    for (const TreatyViolation& v : s.diplomacy.violations) items.push_back({v.day, 5, v.id, [&s, &v] { chronicle_violation(s, v); }});
    for (const auto& [id, cr] : s.crises) {
        items.push_back({cr.started, 7, cr.id, [&s, &cr] { chronicle_crisis(s, cr, false); }});
        if (cr.status == "recovered") items.push_back({cr.ended, 8, cr.id, [&s, &cr] { chronicle_crisis(s, cr, true); }});
    }
    std::stable_sort(items.begin(), items.end(), [](const Item& x, const Item& y) { return std::tie(x.day, x.rank, x.id) < std::tie(y.day, y.rank, y.id); });
    for (const Item& i : items)
        if (i.day <= s.today && i.day >= s.start_day) i.run();
    // 3. What the chronicle cannot hold, said once.
    c.gaps.clear();
    c.gaps.push_back({"scenario", 0, s.start_day, "lo scenario non contiene eventi precedenti all'inizio della campagna: nessuna fondazione o guerra anteriore è ricostruita"});
    const TerritoryState& t = s.territory;
    if (!t.events.empty() && t.events.front().id > 1)
        c.gaps.push_back({"territorial", t.events.front().id - 1, t.events.front().day, "eventi territoriali usciti dal registro ED-3.5 (limite di 20 000) prima della cronologia"});
    std::set<std::uint64_t> treaty_ids;
    for (const Treaty& x : s.treaties) treaty_ids.insert(x.id);
    for (const Treaty& x : s.diplomacy.archive) treaty_ids.insert(x.id);
    std::uint64_t lost_treaties = 0;
    for (std::uint64_t i = 1; i < s.next_treaty_id; ++i) lost_treaties += treaty_ids.count(i) ? 0 : 1;
    if (lost_treaties)
        c.gaps.push_back({"treaty", lost_treaties, s.diplomacy.archive.empty() ? 0 : s.diplomacy.archive.front().ended,
                          "trattati usciti dall'archivio ED-3.6 (limite di 5000) o cancellati prima di ED-3.6"});
    if (!s.diplomacy.violations.empty() && s.diplomacy.violations.front().id > 1)
        c.gaps.push_back({"violation", s.diplomacy.violations.front().id - 1, s.diplomacy.violations.front().day, "violazioni uscite dal registro ED-3.6 (limite di 5000)"});
    if (!s.diplomacy.recognitions.empty() && s.diplomacy.recognitions.front().id > 1)
        c.gaps.push_back({"recognition", s.diplomacy.recognitions.front().id - 1, s.diplomacy.recognitions.front().day, "riconoscimenti usciti dal registro ED-3.6 (limite di 5000)"});
    if (migrated) {
        c.gaps.push_back({"war", 0, s.today, "guerre e battaglie concluse prima della migrazione non hanno un registro: restano solo le righe del diario"});
        if (!s.diplomatic_history.empty())
            c.gaps.push_back({"diplomatic_history", 0, s.today, "la storia diplomatica testuale anteriore a ED-3.6 non è importata (consultabile nella scheda Diplomazia)"});
    }
    c.importing = false;
    c.built = true;
    c.recorded_since = s.today;
}

void install_chronicle(Simulation& simulation, std::shared_ptr<const ChronicleRules> rules) {
    GameState& s = simulation.state();
    s.chronicle.rules = std::move(rules);
    build_chronicle(s, s.chronicle.migrated_from);
    simulation.add_system("chronicle", Phase::Daily, [](GameState& st, Rng&) { observe_wars(st); });
}

// --- reading ---------------------------------------------------------------------------------------------------------------

const ChronicleEvent* chronicle_event(const GameState& s, std::uint64_t id) { return at_id(s, id); }

ChroniclePage query_chronicle(const GameState& s, const ChronicleQuery& q, std::size_t offset, std::size_t limit) {
    const ChronicleState& c = s.chronicle;
    ChroniclePage page;
    // The smallest index that the query names, else every event.
    const std::vector<std::uint32_t>* list = nullptr;
    bool none = false;
    auto pick = [&](const auto& map, const auto& key) {
        const auto it = map.find(key);
        if (it == map.end()) {
            none = true;
            return;
        }
        if (!list || it->second.size() < list->size()) list = &it->second;
    };
    if (!q.state.empty()) pick(c.by_state, q.state);
    if (!q.province.empty()) pick(c.by_province, q.province);
    if (!q.dynasty.empty()) pick(c.by_dynasty, q.dynasty);
    if (q.war) pick(c.by_war, q.war);
    if (q.treaty) pick(c.by_treaty, q.treaty);
    std::vector<std::uint32_t> episode;
    if (q.episode) {
        if (const auto it = c.by_episode.find(q.episode); it != c.by_episode.end()) episode = it->second;
        if (q.episode >= 1 && q.episode <= c.events.size()) episode.insert(episode.begin(), static_cast<std::uint32_t>(q.episode - 1));
        if (!list || episode.size() < list->size()) list = &episode;
    }
    if (none) return page;
    const std::string text = fold_text(q.text);
    const bool dated = !(q.from == 0 && q.to == 0) && q.from <= q.to;
    auto keep = [&](std::uint32_t pos) {
        const ChronicleEvent& e = c.events[pos];
        if (dated && (e.day < q.from || e.day > q.to)) return false;
        if (e.importance < q.min_importance) return false;
        if (!q.categories.empty() && std::find(q.categories.begin(), q.categories.end(), e.category) == q.categories.end()) return false;
        if (!q.provenance.empty() && e.provenance != q.provenance) return false;
        if (!q.state.empty() && e.subject != q.state && std::find(e.others.begin(), e.others.end(), q.state) == e.others.end()) return false;
        if (!q.province.empty() && !std::binary_search(e.provinces.begin(), e.provinces.end(), q.province)) return false;
        if (!q.dynasty.empty() && e.dynasty != q.dynasty) return false;
        if (q.war && e.war != q.war) return false;
        if (q.treaty && e.treaty != q.treaty) return false;
        if (q.episode && e.episode != q.episode && e.id != q.episode) return false;
        if (!text.empty() && (pos >= c.search.size() || c.search[pos].find(text) == std::string::npos)) return false;
        return true;
    };
    auto take = [&](std::uint32_t pos) {
        if (!keep(pos)) return;
        if (page.total >= offset && page.events.size() < limit) page.events.push_back(&c.events[pos]);
        ++page.total;
    };
    if (list) {
        if (q.newest_first)
            for (auto it = list->rbegin(); it != list->rend(); ++it) take(*it);
        else
            for (const std::uint32_t pos : *list) take(pos);
        return page;
    }
    // Every event: the days are in order, so a period is a range.
    std::size_t lo = 0, hi = c.events.size();
    if (dated) {
        lo = static_cast<std::size_t>(std::lower_bound(c.events.begin(), c.events.end(), q.from, [](const ChronicleEvent& e, int d) { return e.day < d; }) - c.events.begin());
        hi = static_cast<std::size_t>(std::upper_bound(c.events.begin(), c.events.end(), q.to, [](int d, const ChronicleEvent& e) { return d < e.day; }) - c.events.begin());
    }
    if (q.newest_first)
        for (std::size_t i = hi; i > lo; --i) take(static_cast<std::uint32_t>(i - 1));
    else
        for (std::size_t i = lo; i < hi; ++i) take(static_cast<std::uint32_t>(i));
    return page;
}

std::string chronicle_name(const ChronicleEvent& e, const std::string& tag) {
    for (const auto& [t, n] : e.names)
        if (t == tag && !n.empty()) return n;
    if (tag.empty()) return "nessuno";
    return "uno Stato senza nome registrato";
}

std::string chronicle_title(const GameState& s, const ChronicleEvent& e) {
    const std::string S = chronicle_name(e, e.subject);
    const std::string O = e.others.empty() ? std::string("un altro Stato") : chronicle_name(e, e.others[0]);
    const std::string P = provinces_text(s, e.provinces);
    auto v = [&](std::size_t i) { return i < e.values.size() ? e.values[i] : std::string(); };
    const std::string& k = e.kind;
    if (e.source == "political" || (e.source.empty() && e.category == "politics")) {
        if (k == "government") return "Nuovo governo in " + S;
        if (k == "regime") return S + " cambia regime";
        if (k == "succession") return v(1).empty() ? "Successione al trono in " + S : v(1) + " sale al trono in " + S;
        if (k == "dynasty_extinct") return v(2).empty() ? "Si estingue la dinastia regnante in " + S : "Si estingue la dinastia " + v(2) + " in " + S;
        if (k == "rename") return (v(4).empty() ? S : v(4)) + " prende il nome di " + (v(5).empty() ? S : v(5));
        if (k == "ideology") return "Cambia l'ideologia di Stato in " + S;
        if (k == "institution") return "Riforma delle istituzioni in " + S;
        if (k == "movement_founded") return "Nasce un movimento di protesta in " + S;
        if (k == "movement_spread") return "Il movimento di protesta si allarga in " + S;
        if (k == "movement_lost_support") return "Un movimento perde sostegno in " + S;
        if (k == "movement_merged") return "Due movimenti si uniscono in " + S;
        if (k == "movement_split") return "Un movimento si divide in " + S;
        if (k == "movement_ended") return "Finisce un movimento di protesta in " + S;
        if (k == "movement_reactivated") return "Una regione autonoma riprende la sua causa in " + S;
        if (k == "insurrection") return "Insurrezione in " + S;
        if (k == "rebel_army") return "Un esercito ribelle si leva in " + S;
        if (k == "civil_war") return "Guerra civile in " + S;
        if (k == "rebel_battle") return "Battaglia tra governo e ribelli in " + S;
        if (k == "province_taken") return "I ribelli prendono " + P;
        if (k == "province_retaken") return "Il governo di " + S + " riprende " + P;
        if (k == "negotiation") return "Trattative tra governo e ribelli in " + S;
        if (k == "concession") return "Il governo di " + S + " fa concessioni ai ribelli";
        if (k == "repression") return "Repressione in " + S;
        if (k == "amnesty") return "Amnistia in " + S;
        if (k == "autonomy") return "Autonomia concessa in " + S;
        if (k == "arrest") return "Arresti politici in " + S;
        if (k == "stalemate") return "Stallo nella guerra civile in " + S;
        if (k == "government_victory") return "Il governo di " + S + " vince i ribelli";
        if (k == "rebel_victory") return "I ribelli vincono in " + S;
        if (k == "compromise") return "Compromesso tra governo e ribelli in " + S;
        if (k == "state_founded") return "Nasce " + S;
        if (k == "independence") return S + " ottiene l'indipendenza" + (e.others.empty() ? "" : " da " + O);
        if (k == "secession") return S + " si separa" + (e.others.empty() ? "" : " da " + O);
        if (k == "territory_lost") return S + " perde territori";
        if (k == "exile") return S + " perde l'ultimo territorio: il governo va in esilio";
        if (k == "state_dissolved") return S + " si dissolve";
        if (k == "successor") return S + " succede a " + O;
        if (k == "unification") return "Unificazione: nasce " + S;
        if (k == "absorbed") return S + " viene assorbito" + (e.others.empty() ? "" : " da " + O);
        if (k == "annexation") return "Annessione di " + S + (e.others.empty() ? "" : " (" + O + ")");
        if (k == "restoration") return S + " viene restaurato";
        if (k == "capital_moved") return S + " trasferisce la capitale" + (v(7).empty() ? "" : " a " + v(7));
        if (k == "recognition") return O + " riconosce " + S;
        if (k == "recognition_refused") return O + " non riconosce " + S;
        if (k == "independence_war") return "Guerra d'indipendenza di " + S;
    }
    if (e.source == "territorial") {
        std::string capital;
        for (const std::string& x : e.values)
            if (x.rfind("capital|", 0) == 0) capital = x.substr(x.rfind('|') + 1);
        if (k == "cession") return S + " cede " + P + " a " + O;
        if (k == "annexation") return O + " annette " + P;
        if (k == "occupation") return P + (e.others.empty() ? " viene occupata" : " occupata da " + O);
        if (k == "liberation") return P + " viene liberata";
        if (k == "rebel_control") return "I ribelli controllano " + P;
        if (k == "control_returned") return "Il controllo di " + P + " torna ai proprietari";
        if (k == "rebel_withdrawal") return "I ribelli lasciano " + P;
        if (k == "capital_moved") return S + " trasferisce la capitale" + (capital.empty() ? "" : " a " + capital);
        if (k == "incorporation") return O + " incorpora " + P;
        if (k == "independence" || k == "secession" || k == "fragmentation" || k == "unification" || k == "restoration")
            return P + " passano " + (e.others.empty() ? "a un nuovo Stato" : "a " + O);
        return P + (e.others.empty() ? " cambia sovranità" : " passa da " + S + " a " + O);
    }
    if (e.source == "treaty" || e.source == "treaty_end" || e.source == "violation" || k == "alliance_at_start") {
        const std::string type = k.substr(0, k.rfind('_'));
        if (k == "alliance_at_start") return S + " e " + O + " sono alleati all'inizio della campagna";
        if (e.source == "violation") return S + " viola " + lower(treaty_type_name(v(0))) + " con " + O;
        if (e.source == "treaty_end") {
            const std::string status = k.substr(k.rfind('_') + 1);
            return treaty_type_name(type) + " tra " + S + " e " + O + ": " + treaty_status_name(status);
        }
        if (type == "alliance") return S + " e " + O + " stringono un'alleanza";
        if (type == "non_aggression") return "Patto di non aggressione tra " + S + " e " + O;
        if (type == "military_access") return S + " concede l'accesso militare a " + O;
        if (type == "guarantee") return S + " garantisce l'indipendenza di " + O;
        if (type == "royal_marriage") return "Matrimonio dinastico tra " + S + " e " + O;
        if (type == "peace") return "Pace tra " + S + " e " + O;
        if (type == "trade_exemption" || type == "tariff_reduction") return "Accordo commerciale tra " + S + " e " + O;
        if (type == "embargo") return S + " impone l'embargo a " + O;
        return treaty_type_name(type) + " tra " + S + " e " + O;
    }
    if (e.source == "recognition") {
        if (k == "recognition_recognized") return S + " riconosce " + O;
        if (k == "recognition_refused") return S + " non riconosce " + O;
        if (k == "recognition_revoked") return S + " revoca il riconoscimento di " + O;
        if (k == "recognition_requested") return S + " chiede il riconoscimento a " + O;
    }
    if (e.source == "heraldry") {
        if (k == "heraldry_restoration") return S + " riprende uno stemma del passato";
        if (k == "heraldry_founding") return "Il primo stemma di " + S;
        if (k == "heraldry_dynastic" || k == "heraldry_succession") return "Lo stemma di " + S + " cambia con la dinastia";
        return "Nuovo stemma per " + S;
    }
    if (k == "battle") return "Battaglia di " + P + ": vince " + chronicle_name(e, v(0));
    if (k == "war_declared") return S + " dichiara guerra a " + O;
    if (k == "war_joined") return S + " entra in guerra contro " + O;
    if (k == "war_ended") return "Fine della guerra tra " + S + " e " + O;
    if (k == "war_at_start") return S + " e " + O + " sono in guerra all'inizio della campagna";
    if (k == "war_in_progress") return S + " e " + O + " sono in guerra (in corso alla migrazione)";
    if (e.category == "economy" && k.rfind("crisis_", 0) == 0) {  // only the crises have their title (another kind: the generic one)
        static const std::map<std::string, std::string> words{{"supply", "alimentare"}, {"financial", "finanziaria"}, {"commercial", "commerciale"}, {"monetary", "monetaria"}};
        const bool end = k.size() > 4 && k.compare(k.size() - 4, 4, "_end") == 0;
        const std::string kind = k.substr(7, end ? k.size() - 11 : std::string::npos);
        const auto w = words.find(kind);
        const std::string what = "crisi " + (w == words.end() ? std::string("economica") : w->second);
        return (end ? "Fine della " : "Inizia una ") + what + (e.subject.empty() ? "" : " in " + S);
    }
    if (k == "campaign_start") return "Situazione iniziale della campagna — " + std::to_string(from_serial(e.day).year);
    if (k == "initial_state") return S + " all'inizio della campagna";
    return chronicle_category_name(e.category) + ": " + S;
}

const std::vector<std::string>& chronicle_categories() {
    static const std::vector<std::string> c{"politics", "dynasty", "states", "territory", "war", "military", "diplomacy", "economy", "society", "heraldry", "nature", "other"};
    return c;
}
std::string chronicle_category_name(const std::string& c) {
    static const std::map<std::string, std::string> n{{"politics", "Politica"}, {"dynasty", "Dinastia"}, {"states", "Stati"}, {"territory", "Territorio"},
        {"war", "Guerra"}, {"military", "Militare"}, {"diplomacy", "Diplomazia"}, {"economy", "Economia"}, {"society", "Società"},
        {"heraldry", "Araldica"}, {"nature", "Eventi naturali"}, {"other", "Altro"}};
    const auto it = n.find(c);
    return it == n.end() ? "Altro" : it->second;
}
std::string chronicle_importance_name(int i) {
    static const char* names[] = {"minore", "normale", "importante", "maggiore", "epocale"};
    return names[std::clamp(i, 1, 5) - 1];
}
std::string chronicle_provenance_name(const std::string& p) {
    static const std::map<std::string, std::string> n{{"scenario", "dato iniziale dello scenario"}, {"simulation", "evento della simulazione"},
        {"player", "azione del giocatore"}, {"migration", "ricostruito da un registro esistente"}, {"developer", "strumento di sviluppo"}, {"derived", "informazione derivata"}};
    const auto it = n.find(p);
    return it == n.end() ? "provenienza non registrata" : it->second;
}
std::string chronicle_reliability_name(const std::string& r) {
    static const std::map<std::string, std::string> n{{"documented", "storicamente documentato"}, {"reconstruction", "ricostruzione storica"},
        {"unverified", "dato dello scenario, non verificato"}, {"simulated", "evento simulato"}, {"migrated", "evento migrato"}, {"incomplete", "informazione incompleta"}};
    const auto it = n.find(r);
    return it == n.end() ? "non indicata" : it->second;
}

// --- the past map ----------------------------------------------------------------------------------------------------------

PastMap past_map(const GameState& s, int day) {
    PastMap m;
    m.day = day;
    const ChronicleState& c = s.chronicle;
    // Undo, newest first, every territorial change after `day`.
    std::map<std::string, std::string> owner, controller;
    for (auto it = c.events.rbegin(); it != c.events.rend() && it->day > day; ++it) {
        if (it->source != "territorial") continue;
        for (auto v = it->values.rbegin(); v != it->values.rend(); ++v) {
            if (v->rfind("capital|", 0) == 0) continue;
            std::vector<std::string> f;
            std::size_t from = 0;
            for (std::size_t at = v->find('|'); ; at = v->find('|', from)) {
                f.push_back(v->substr(from, at == std::string::npos ? std::string::npos : at - from));
                if (at == std::string::npos) break;
                from = at + 1;
            }
            if (f.size() != 5) continue;
            if (f[1] != f[2]) owner[f[0]] = f[1];
            if (f[3] != f[4]) controller[f[0]] = f[3];
        }
    }
    for (const auto& [p, o] : owner)
        if (const world::ProvinceState* ps = s.campaign.state(p); ps && ps->owner != o) m.owner[p] = o;
    for (const auto& [p, o] : controller)
        if (const world::ProvinceState* ps = s.campaign.state(p); ps && ps->controller != o) m.controller[p] = o;
    // Coverage: the chronicle records since `recorded_since` and imported what the territorial registry still held.
    m.covered_from = s.start_day;
    for (const ChronicleGap& g : c.gaps)
        if (g.source == "territorial") m.covered_from = std::max(m.covered_from, g.until);
    if (!chronicle_rules(s).record_occupations) m.note = "le occupazioni non sono registrate: il controllo del passato non è ricostruito; ";
    m.complete = day >= m.covered_from && chronicle_rules(s).record_occupations;
    if (day < m.covered_from) m.note += "prima del " + format_iso(from_serial(m.covered_from)) + " la cronologia territoriale è incompleta";
    return m;
}

// --- invariants ------------------------------------------------------------------------------------------------------------

void check_chronicle(const GameState& s, std::vector<std::string>& out) {
    const ChronicleState& c = s.chronicle;
    if (!c.built) return;
    static const std::set<std::string> provenances{"scenario", "simulation", "player", "migration", "developer", "derived"};
    static const std::set<std::string> reliabilities{"documented", "reconstruction", "unverified", "simulated", "migrated", "incomplete"};
    if (c.next_id != c.events.size() + 1) out.push_back("cronologia: contatore degli identificativi non allineato");
    std::set<std::string> keys;
    int last_day = INT_MIN;
    for (std::size_t i = 0; i < c.events.size(); ++i) {
        const ChronicleEvent& e = c.events[i];
        const std::string id = "evento storico " + std::to_string(e.id);
        if (e.id != i + 1) out.push_back(id + ": identificativo fuori posto");
        if (e.day < s.start_day || e.day > s.today) out.push_back(id + ": data fuori dalla campagna");
        if (e.day < last_day) out.push_back(id + ": fuori ordine cronologico");
        last_day = std::max(last_day, e.day);
        if (e.category.empty() || e.kind.empty()) out.push_back(id + ": senza categoria o tipo");
        if (e.importance < 1 || e.importance > 5) out.push_back(id + ": importanza non valida");
        if (!provenances.count(e.provenance)) out.push_back(id + ": provenienza non valida");
        if (!reliabilities.count(e.reliability)) out.push_back(id + ": attendibilità non valida");
        if (!e.source.empty() && e.source_id != 0 && !keys.insert(e.source + ":" + std::to_string(e.source_id)).second)
            out.push_back(id + ": stesso fatto registrato due volte (" + e.source + " " + std::to_string(e.source_id) + ")");
        auto named = [&](const std::string& t) {
            if (t.empty()) return;
            const bool has = std::any_of(e.names.begin(), e.names.end(), [&](const auto& n) { return n.first == t; });
            if (!has) out.push_back(id + ": manca il nome dell'epoca di " + t);
        };
        named(e.subject);
        for (const std::string& t : e.others) named(t);
        for (const std::string& p : e.provinces)
            if (!s.campaign.provinces.count(p)) out.push_back(id + ": provincia inesistente " + p);
        for (const std::uint64_t r : e.related)
            if (r == 0 || r >= e.id) out.push_back(id + ": collegamento a un evento non precedente");
        if (e.episode >= e.id) out.push_back(id + ": episodio che non lo precede");
        if (e.war > e.id) out.push_back(id + ": guerra che non lo precede");
    }
    for (const auto& [k, w] : c.open_wars) {
        const ChronicleEvent* e = w >= 1 && w <= c.events.size() ? &c.events[w - 1] : nullptr;
        if (!e || e->war != e->id) out.push_back("cronologia: guerra aperta " + k + " senza la sua dichiarazione");
    }
    // A territorial event still in the registry of ED-3.5 names the same provinces.
    std::unordered_map<std::uint64_t, const TerritorialEvent*> territorial;
    for (const TerritorialEvent& t : s.territory.events) territorial.emplace(t.id, &t);
    for (const ChronicleEvent& e : c.events) {
        if (e.source != "territorial") continue;
        const auto it = territorial.find(e.source_id);
        if (it == territorial.end()) continue;
        std::vector<std::string> p;
        for (const TerritorialChange& ch : it->second->changes) p.push_back(ch.province);
        std::sort(p.begin(), p.end());
        p.erase(std::unique(p.begin(), p.end()), p.end());
        if (p != e.provinces) out.push_back("evento storico " + std::to_string(e.id) + ": province diverse dall'evento territoriale " + std::to_string(e.source_id));
    }
    if (c.indexed && c.search.size() != c.events.size()) out.push_back("cronologia: indice di ricerca non allineato");
}

}  // namespace aeternum::sim

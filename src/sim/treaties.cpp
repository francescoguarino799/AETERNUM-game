#include "sim/treaties.hpp"

#include "sim/strategy.hpp"
#include "sim/chronicle.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>

#include "sim/policy.hpp"
#include "sim/simulation.hpp"
#include "sim/state_formation.hpp"
#include "sim/territory.hpp"
#include "sim/war_peace.hpp"
#include "world/world_map.hpp"

namespace aeternum::sim {

namespace {

std::string name_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

bool pair_is(const std::string& x, const std::string& y, const std::string& a, const std::string& b) { return (x == a && y == b) || (x == b && y == a); }

bool alive(const GameState& s, const std::string& tag) { return !tag.empty() && provinces_held(s, tag) > 0; }

int months_after(int day, int months) {
    const Date d = from_serial(day);
    const int m = d.month - 1 + months;
    return to_serial(Date{d.year + m / 12, m % 12 + 1, std::min(d.day, 28)});
}

int men_of(const GameState& s, const std::string& tag) {
    int men = 0;
    for (const auto& [id, a] : s.armies)
        if (a.owner == tag) men += a.men();
    return men;
}

std::string date_it(int day) { return format_it(from_serial(day)); }

// The day a relation of the campaign began, as diplomacy.cpp reads it: a date, or 1 January of its year.
int relation_day(const GameState& s, const std::string& since) {
    if (const auto d = parse_date(since)) return to_serial(*d);
    if (since.size() >= 4 && std::all_of(since.begin(), since.begin() + 4, [](char c) { return c >= '0' && c <= '9'; })) return to_serial(Date{std::stoi(since.substr(0, 4)), 1, 1});
    return s.start_day;
}

void tell(GameState& s, const std::string& a, const std::string& b, const std::string& kind, const std::string& text, bool record = true) {
    if (!record) return;
    if (!s.player.empty() && (a == s.player || b == s.player)) s.log.push_back({s.today, kind, s.player, text});
    s.diplomatic_history.push_back({s.today, kind, a, b, text});
}

const std::set<std::string>& needs_recognition() {
    static const std::set<std::string> types = {"alliance", "non_aggression", "royal_marriage", "trade_exemption", "tariff_reduction", "military_access", "guarantee"};
    return types;
}

const std::set<std::string>& directed_types() {
    static const std::set<std::string> types = {"military_access", "guarantee", "embargo"};
    return types;
}

template <class T>
void cap(std::vector<T>& v, std::size_t max) {
    if (v.size() > max) v.erase(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() - max));
}

// The map's provinces by id, built once per map.
const std::unordered_map<std::string, std::size_t>& map_index(const world::WorldMap& map) {
    static const world::WorldMap* built_for = nullptr;
    static std::size_t built_size = 0;
    static std::unordered_map<std::string, std::size_t> index;
    if (built_for != &map || built_size != map.provinces.size()) {
        index.clear();
        for (std::size_t i = 0; i < map.provinces.size(); ++i) index[map.provinces[i].id] = i;
        built_for = &map;
        built_size = map.provinces.size();
    }
    return index;
}

std::vector<std::string> land_neighbours(const GameState& s, const std::string& province) {
    std::vector<std::string> out;
    if (!s.geography) return out;
    const auto& index = map_index(*s.geography);
    const auto at = index.find(province);
    if (at == index.end()) return out;
    for (const std::uint32_t nb : s.geography->provinces[at->second].neighbors)
        if (nb < s.geography->provinces.size()) out.push_back(s.geography->provinces[nb].id);
    return out;
}

const char* clause_word(const std::string& kind) {
    static const std::map<std::string, const char*> words = {
        {"mutual_defence", "Difesa reciproca"}, {"no_war", "Nessuna guerra tra le parti"}, {"dynastic_tie", "Legame tra le case"}, {"embargo", "Embargo sulle merci"},
        {"duty_exemption", "Esenzione dai dazi"}, {"tariff_reduction", "Riduzione dei dazi"}, {"passage", "Passaggio degli eserciti"},
        {"guarantee", "Garanzia d'indipendenza"}, {"end_hostilities", "Cessazione delle ostilità"}, {"truce", "Tregua"}, {"recognition", "Riconoscimento"},
        {"cede_province", "Cessione di provincia"}, {"return_province", "Restituzione di provincia"}, {"liberate_state", "Liberazione di uno Stato"},
        {"independence", "Indipendenza"}, {"vassalize", "Vassallaggio"}, {"personal_union", "Unione personale"}, {"common_ruler", "Sovrano comune"},
        {"abdication", "Abdicazione"}, {"annex", "Annessione"}, {"reparations", "Riparazioni"}, {"release_prisoner", "Liberazione di un prigioniero"},
        {"ransom", "Riscatto"}, {"status_quo", "Status quo"}, {"renounce_claim", "Rinuncia a una rivendicazione"}};
    const auto it = words.find(kind);
    return it == words.end() ? nullptr : it->second;
}

}  // namespace

// --- the registry -------------------------------------------------------------------------------------------------------

std::vector<TreatyClause> default_clauses(const std::string& type, const std::string& a, const std::string& b) {
    if (type == "alliance") return {{"mutual_defence", "", "", {}, 0, "ciascuna parte entra in guerra in difesa dell'altra se attaccata", "abbandonare l'alleato in guerra: violazione"}};
    if (type == "non_aggression") return {{"no_war", "", "", {}, 0, "nessuna guerra tra le parti fino al termine", "dichiarare guerra all'altra parte: violazione"}};
    if (type == "royal_marriage") return {{"dynastic_tie", "", "", {}, 0, "legame tra le due case regnanti", "una guerra tra le due lo scioglie"}};
    if (type == "embargo") return {{"embargo", a, b, {}, 0, "nessuno scambio di merci con l'altro Stato", "nessuna: si revoca quando si vuole"}};
    if (type == "trade_exemption") return {{"duty_exemption", "", "", {}, 0, "le merci dell'altra parte non pagano dazi d'importazione", "nessuna: si chiude quando si vuole"}};
    if (type == "tariff_reduction") return {{"tariff_reduction", "", "", {}, 0, "dazi d'importazione ridotti per le merci dell'altra parte", "nessuna: si chiude quando si vuole"}};
    if (type == "military_access") return {{"passage", a, b, {}, 0, "lascia passare gli eserciti dell'altro Stato fino al termine", "revocarlo prima del termine: violazione"}};
    if (type == "guarantee") return {{"guarantee", a, b, {}, 0, "entra in guerra contro chi dichiara guerra allo Stato garantito", "non difenderlo, o ritirare la garanzia mentre è in guerra: violazione"}};
    if (type == "peace") return {{"end_hostilities", "", "", {}, 0, "fine della guerra tra le parti", ""}, {"truce", "", "", {}, 0, "nessuna guerra tra le parti fino al termine della tregua", ""}};
    return {};
}

std::uint64_t sign_treaty(GameState& s, Treaty t) {
    if (t.id == 0) t.id = s.next_treaty_id++;
    if (t.since == 0) t.since = s.today;
    if (t.proposed == 0) t.proposed = t.since;
    if (t.clauses.empty()) t.clauses = default_clauses(t.type, t.a, t.b);
    t.status = "active";
    t.ended = 0;
    t.end_reason.clear();
    const std::uint64_t id = t.id;
    s.treaties.push_back(std::move(t));
    chronicle_treaty_signed(s, s.treaties.back());  // ED-3.7
    return id;
}

bool end_treaty(GameState& s, std::uint64_t id, const std::string& status, const std::string& reason) {
    const auto it = std::find_if(s.treaties.begin(), s.treaties.end(), [&](const Treaty& t) { return t.id == id; });
    if (it == s.treaties.end()) return false;
    Treaty t = *it;
    s.treaties.erase(it);
    t.status = status;
    t.ended = s.today;
    t.end_reason = reason;
    // What the treaty documented ends with it: the relation of an alliance, the truce of a peace.
    if (t.type == "alliance") {
        auto& rel = s.campaign.relations;
        rel.erase(std::remove_if(rel.begin(), rel.end(), [&](const world::Relation& x) { return x.type == "alliance" && pair_is(x.a, x.b, t.a, t.b); }), rel.end());
        s.changes.owners = true;
    } else if (t.type == "peace") {
        s.truces.erase(std::remove_if(s.truces.begin(), s.truces.end(), [&](const Truce& x) { return pair_is(x.a, x.b, t.a, t.b) && x.until == t.until; }), s.truces.end());
    } else if (t.type == "military_access") {
        s.changes.owners = true;  // the paths of the armies
    }
    s.diplomacy.archive.push_back(std::move(t));
    chronicle_treaty_ended(s, s.diplomacy.archive.back());  // ED-3.7
    cap(s.diplomacy.archive, DiplomacyState::kArchiveMax);
    return true;
}

int end_treaties_where(GameState& s, const std::function<bool(const Treaty&)>& which, const std::string& status, const std::string& reason) {
    std::vector<std::uint64_t> ids;
    for (const Treaty& t : s.treaties)
        if (which(t)) ids.push_back(t.id);
    for (const std::uint64_t id : ids) (void)end_treaty(s, id, status, reason);
    return static_cast<int>(ids.size());
}

const Treaty* find_treaty(const GameState& s, std::uint64_t id) {
    for (const Treaty& t : s.treaties)
        if (t.id == id) return &t;
    for (auto it = s.diplomacy.archive.rbegin(); it != s.diplomacy.archive.rend(); ++it)
        if (it->id == id) return &*it;
    return nullptr;
}

const Treaty* treaty_in_force(const GameState& s, const std::string& type, const std::string& a, const std::string& b) {
    for (const Treaty& t : s.treaties)
        if (t.type == type && pair_is(t.a, t.b, a, b) && (t.until == 0 || t.until > s.today)) return &t;
    return nullptr;
}

const Treaty* directed_treaty(const GameState& s, const std::string& type, const std::string& a, const std::string& b) {
    for (const Treaty& t : s.treaties)
        if (t.type == type && t.a == a && t.b == b && (t.until == 0 || t.until > s.today)) return &t;
    return nullptr;
}

std::vector<const Treaty*> treaties_of_state(const GameState& s, const std::string& tag, bool archived) {
    std::vector<const Treaty*> out;
    for (const Treaty& t : s.treaties)
        if (t.a == tag || t.b == tag) out.push_back(&t);
    if (archived)
        for (auto it = s.diplomacy.archive.rbegin(); it != s.diplomacy.archive.rend(); ++it)
            if (it->a == tag || it->b == tag) out.push_back(&*it);
    return out;
}

namespace {
// The treaty with its article, as the messages before ED-3.6 said it ("scade l'esenzione dai dazi tra ...").
std::string treaty_phrase(const std::string& type) {
    static const std::map<std::string, std::string> words = {
        {"alliance", "l'alleanza"}, {"non_aggression", "il patto di non aggressione"}, {"royal_marriage", "il matrimonio dinastico"}, {"embargo", "l'embargo"},
        {"trade_exemption", "l'esenzione dai dazi"}, {"tariff_reduction", "la riduzione dei dazi"}, {"military_access", "l'accesso militare"},
        {"guarantee", "la garanzia d'indipendenza"}, {"peace", "il trattato di pace"}};
    const auto it = words.find(type);
    return it == words.end() ? type : it->second;
}
}  // namespace

int expire_treaties(GameState& s, const std::function<bool(const Treaty&)>& which) {
    std::vector<Treaty> due;
    for (const Treaty& t : s.treaties)
        if (t.until != 0 && t.until <= s.today && (!which || which(t))) due.push_back(t);
    const TreatyRules defaults;
    const TreatyRules& q = s.diplomacy_rules ? s.diplomacy_rules->treaties : defaults;
    for (const Treaty& t : due) {
        (void)end_treaty(s, t.id, "expired", "giunto al termine");
        if (t.type != "embargo") {  // kept to its term
            change_trust(s, q, t.a, t.b, q.trust_kept);
            change_trust(s, q, t.b, t.a, q.trust_kept);
        }
        if (t.type == "peace") continue;  // the end of the truce is told by the diplomacy system
        const std::string kind = t.type == "non_aggression" ? "pact_expired" : (t.type == "trade_exemption" || t.type == "tariff_reduction") ? "trade_treaty_expired" : "treaty_expired";
        tell(s, t.a, t.b, kind, "scade " + treaty_phrase(t.type) + " tra " + name_of(s, t.a) + " e " + name_of(s, t.b));
    }
    return static_cast<int>(due.size());
}

std::string treaty_type_name(const std::string& type) {
    static const std::map<std::string, std::string> names = {
        {"alliance", "Alleanza"}, {"non_aggression", "Patto di non aggressione"}, {"royal_marriage", "Matrimonio dinastico"}, {"embargo", "Embargo"},
        {"trade_exemption", "Esenzione dai dazi"}, {"tariff_reduction", "Riduzione dei dazi"}, {"military_access", "Accesso militare"},
        {"guarantee", "Garanzia d'indipendenza"}, {"peace", "Trattato di pace"}};
    const auto it = names.find(type);
    return it == names.end() ? type : it->second;
}

std::string treaty_status_name(const std::string& status) {
    static const std::map<std::string, std::string> names = {{"active", "in vigore"}, {"expired", "scaduto"}, {"terminated", "terminato"}, {"violated", "violato"}, {"annulled", "annullato"}};
    const auto it = names.find(status);
    return it == names.end() ? status : it->second;
}

std::string clause_name(const std::string& kind) {
    const char* w = clause_word(kind);
    return w ? std::string(w) : kind;
}

// --- alliances and peace --------------------------------------------------------------------------------------------------

void form_alliance(GameState& s, const std::string& a, const std::string& b, const std::string& cause, const std::string& source) {
    s.campaign.relations.push_back({"alliance", a, b, format_iso(s.date()), "game", "", cause});
    s.changes.owners = true;  // access and borders of the map follow the relations
    Treaty t;
    t.type = "alliance";
    t.a = a;
    t.b = b;
    t.cause = cause;
    t.source = source;
    (void)sign_treaty(s, std::move(t));
}

bool end_alliance(GameState& s, const std::string& a, const std::string& b, const std::string& status, const std::string& reason) {
    bool had = false;
    for (const world::Relation& x : s.campaign.relations) had = had || (x.type == "alliance" && pair_is(x.a, x.b, a, b));
    if (!had) return false;
    if (const Treaty* t = treaty_in_force(s, "alliance", a, b)) (void)end_treaty(s, t->id, status, reason);
    auto& rel = s.campaign.relations;  // a relation without its treaty (none should be left) goes too
    rel.erase(std::remove_if(rel.begin(), rel.end(), [&](const world::Relation& x) { return x.type == "alliance" && pair_is(x.a, x.b, a, b); }), rel.end());
    s.changes.owners = true;
    return true;
}

std::uint64_t make_truce(GameState& s, const std::string& a, const std::string& b, int until, const std::vector<PeaceClause>& applied, const std::string& cause) {
    s.truces.push_back({a, b, until});
    Treaty t;
    t.type = "peace";
    t.a = a;
    t.b = b;
    t.until = until;
    t.cause = cause;
    t.clauses.push_back({"end_hostilities", "", "", {}, 0, "fine della guerra tra le parti", ""});
    for (const PeaceClause& c : applied) {
        if (c.kind == "status_quo") continue;
        TreatyClause tc;
        tc.kind = c.kind;
        tc.party = c.tag;
        if (!c.province.empty()) tc.provinces.push_back(c.province);
        tc.months = c.months;
        tc.obligation = clause_name(c.kind) + (c.province.empty() ? "" : " (" + c.province + ")") + (c.tag.empty() ? "" : ": " + name_of(s, c.tag));
        t.clauses.push_back(std::move(tc));
    }
    t.clauses.push_back({"truce", "", "", {}, std::max(0, (until - s.today) * 12 / 365), "nessuna guerra tra le parti fino al " + date_it(until), ""});
    return sign_treaty(s, std::move(t));
}

void close_diplomacy_of(GameState& s, const std::string& tag, const std::string& reason) {
    (void)end_treaties_where(s, [&](const Treaty& t) { return t.a == tag || t.b == tag; }, "annulled", reason);
    auto& rel = s.campaign.relations;
    rel.erase(std::remove_if(rel.begin(), rel.end(), [&](const world::Relation& x) { return x.type == "alliance" && (x.a == tag || x.b == tag); }), rel.end());
    s.truces.erase(std::remove_if(s.truces.begin(), s.truces.end(), [&](const Truce& t) { return t.a == tag || t.b == tag; }), s.truces.end());
    s.proposals.erase(std::remove_if(s.proposals.begin(), s.proposals.end(), [&](const Proposal& p) { return p.from == tag || p.to == tag; }), s.proposals.end());
    s.changes.owners = true;
}

// --- recognition ---------------------------------------------------------------------------------------------------------

void note_recognition(GameState& s, const std::string& by, const std::string& of, const std::string& kind, const std::string& cause, const std::string& source,
                      std::uint64_t treaty, std::uint64_t political_event) {
    s.diplomacy.recognitions.push_back({s.diplomacy.next_recognition_id++, s.today, by, of, kind, cause, source, treaty, political_event});
    chronicle_recognition(s, s.diplomacy.recognitions.back());  // ED-3.7
    cap(s.diplomacy.recognitions, DiplomacyState::kRecordsMax);
}

std::vector<const RecognitionRecord*> recognition_records(const GameState& s, const std::string& tag, std::size_t limit) {
    std::vector<const RecognitionRecord*> out;
    for (auto it = s.diplomacy.recognitions.rbegin(); it != s.diplomacy.recognitions.rend(); ++it) {
        if (it->by != tag && it->of != tag) continue;
        out.push_back(&*it);
        if (limit && out.size() >= limit) break;
    }
    return out;
}

RecognitionView recognition_view(const GameState& s, const std::string& tag) {
    RecognitionView v;
    const auto id = s.identities.find(tag);
    const bool dynamic = id != s.identities.end() && id->second.dynamic;
    for (const world::Nation& n : s.campaign.nations) {
        if (n.tag == tag || !alive(s, n.tag) || is_dissolved(s, n.tag)) continue;
        if (recognizes(s, n.tag, tag)) v.by.push_back(n.tag);
        else if (id != s.identities.end() && std::binary_search(id->second.refused_by.begin(), id->second.refused_by.end(), n.tag)) v.refused.push_back(n.tag);
        else v.not_yet.push_back(n.tag);
    }
    v.universal = !dynamic && v.refused.empty() && v.not_yet.empty();
    return v;
}

int annul_for_recognition(GameState& s, const std::string& a, const std::string& b) {
    return end_treaties_where(s, [&](const Treaty& t) { return needs_recognition().count(t.type) && pair_is(t.a, t.b, a, b); }, "annulled",
                              "riconoscimento revocato");
}

// --- trust -----------------------------------------------------------------------------------------------------------------

int trust(const GameState& s, const std::string& from, const std::string& to) {
    const auto it = s.diplomacy.trust.find(from + ">" + to);
    return it == s.diplomacy.trust.end() ? 0 : it->second;
}

void change_trust(GameState& s, const TreatyRules& q, const std::string& from, const std::string& to, int points) {
    if (from.empty() || to.empty() || from == to || points == 0) return;
    const std::string key = from + ">" + to;
    const int v = std::clamp(trust(s, from, to) + points, q.trust_min, q.trust_max);
    if (v == 0) s.diplomacy.trust.erase(key);
    else s.diplomacy.trust[key] = v;
}

// --- violations ------------------------------------------------------------------------------------------------------------

std::uint64_t record_violation(GameState& s, const DiplomacyRules& r, std::uint64_t treaty, const std::string& clause, const std::string& by, const std::string& against,
                               const std::string& event, std::vector<std::string> extra) {
    const Treaty* t = find_treaty(s, treaty);
    TreatyViolation v;
    v.id = s.diplomacy.next_violation_id++;
    v.treaty = treaty;
    v.treaty_type = t ? t->type : std::string();
    v.clause = clause;
    v.by = by;
    v.against = against;
    v.day = s.today;
    v.event = event;
    const TreatyRules& q = r.treaties;
    change_trust(s, q, against, by, q.trust_violation);
    change_opinion(s, r, against, by, q.violation_opinion);
    v.consequences.push_back("fiducia di " + name_of(s, against) + " " + std::to_string(q.trust_violation));
    v.consequences.push_back("opinione di " + name_of(s, against) + " " + std::to_string(q.violation_opinion));
    const std::string type = v.treaty_type;
    if (t && t->status == "active" && end_treaty(s, treaty, "violated", event)) v.consequences.push_back(treaty_type_name(type) + " cessa: violato");
    for (std::string& c : extra) v.consequences.push_back(std::move(c));
    tell(s, by, against, "treaty_violated", name_of(s, by) + " viola " + treaty_type_name(type) + " con " + name_of(s, against) + ": " + event);
    s.diplomacy.violations.push_back(std::move(v));
    chronicle_violation(s, s.diplomacy.violations.back());  // ED-3.7
    cap(s.diplomacy.violations, DiplomacyState::kRecordsMax);
    return s.diplomacy.violations.back().id;
}

std::vector<const TreatyViolation*> violations_of(const GameState& s, const std::string& tag, std::size_t limit) {
    std::vector<const TreatyViolation*> out;
    for (auto it = s.diplomacy.violations.rbegin(); it != s.diplomacy.violations.rend(); ++it) {
        if (it->by != tag && it->against != tag) continue;
        out.push_back(&*it);
        if (limit && out.size() >= limit) break;
    }
    return out;
}

// --- cooldowns -------------------------------------------------------------------------------------------------------------

bool cooling(const GameState& s, const std::string& kind, const std::string& from, const std::string& to) {
    const auto it = s.diplomacy.cooldowns.find(kind + ":" + from + ">" + to);
    return it != s.diplomacy.cooldowns.end() && it->second > s.today;
}

void start_cooldown(GameState& s, const std::string& kind, const std::string& from, const std::string& to, int months) {
    if (months <= 0) return;
    s.diplomacy.cooldowns[kind + ":" + from + ">" + to] = months_after(s.today, months);
    // A proposal of that kind between the two waits no more.
    s.proposals.erase(std::remove_if(s.proposals.begin(), s.proposals.end(), [&](const Proposal& p) { return p.kind == kind && p.from == from && p.to == to; }), s.proposals.end());
}

namespace {

// A proposal to the player: one of a kind at a time, never while cooling. True when made.
bool ask_player(GameState& s, const DiplomacyRules& r, const std::string& kind, const std::string& from, const std::string& to, const std::string& what) {
    for (const Proposal& p : s.proposals)
        if (p.kind == kind && p.from == from && p.to == to) return false;
    if (cooling(s, kind, from, to)) return false;
    s.proposals.push_back({s.next_proposal_id++, kind, from, to, s.today, s.today + r.proposal_days});
    s.log.push_back({s.today, "proposal_received", to, name_of(s, from) + " chiede " + what + ": rispondi entro " + std::to_string(r.proposal_days) + " giorni nel suo pannello (Diplomazia)"});
    s.diplomatic_history.push_back({s.today, "proposal", from, to, "proposta: " + what});
    return true;
}

ActionResult pair_ok(const GameState& s, const std::string& a, const std::string& b) {
    if (a.empty() || b.empty() || a == b || !s.campaign.nation(a) || !s.campaign.nation(b)) return {false, "serve un altro Stato"};
    if (is_dissolved(s, a) || is_dissolved(s, b)) return {false, "uno dei due Stati non esiste più"};
    if (!alive(s, a) || !alive(s, b)) return {false, "entrambi gli Stati devono avere province"};
    if (at_war(s, a, b)) return {false, "i due Stati sono in guerra"};
    if (!recognizes(s, a, b)) return {false, name_of(s, a) + " non riconosce " + name_of(s, b)};
    if (!recognizes(s, b, a)) return {false, name_of(s, b) + " non riconosce " + name_of(s, a)};
    return {true, {}};
}

int guarantees_given(const GameState& s, const std::string& tag) {
    int n = 0;
    for (const Treaty& t : s.treaties) n += t.type == "guarantee" && t.a == tag ? 1 : 0;
    return n;
}

}  // namespace

// --- military access -------------------------------------------------------------------------------------------------------

std::vector<std::string> access_granted_to(const GameState& s, const std::string& tag) {
    std::vector<std::string> out;
    for (const Treaty& t : s.treaties)
        if (t.type == "military_access" && t.b == tag && (t.until == 0 || t.until > s.today)) out.push_back(t.a);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

ActionResult weigh_access(const GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& grantor, const std::string& asker) {
    for (const std::string& e : enemies_of(s, asker))
        if (allied(s, grantor, e)) return {false, name_of(s, grantor) + " è alleato di " + name_of(s, e) + ", in guerra con " + name_of(s, asker)};
    const int o = opinion(s, r, g, grantor, asker).total;
    if (o < r.treaties.access_accept_opinion)
        return {false, name_of(s, grantor) + " rifiuta: la sua opinione è " + std::to_string(o) + ", servono " + std::to_string(r.treaties.access_accept_opinion)};
    return {true, {}};
}

ActionResult can_request_access(const GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& asker, const std::string& grantor, int months) {
    if (auto p = pair_ok(s, asker, grantor); !p.ok) return p;
    if (std::find(r.treaties.access_months.begin(), r.treaties.access_months.end(), months) == r.treaties.access_months.end()) return {false, "durata non prevista"};
    if (directed_treaty(s, "military_access", grantor, asker)) return {false, "l'accesso è già concesso"};
    if (cooling(s, "military_access", asker, grantor)) return {false, "già chiesto di recente: " + name_of(s, grantor) + " ha rifiutato"};
    if (grantor == s.player) return {true, {}};  // the player answers a proposal
    return weigh_access(s, r, g, grantor, asker);
}

ActionResult request_access(GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& asker, const std::string& grantor, int months, bool record) {
    if (auto c = can_request_access(s, r, g, asker, grantor, months); !c.ok) return c;
    if (grantor == s.player) {
        if (!ask_player(s, r, "military_access", asker, grantor, "l'accesso militare per i suoi eserciti")) return {false, "c'è già una richiesta in attesa"};
        return {true, {}};
    }
    return grant_access(s, r, grantor, asker, months, record);
}

ActionResult can_grant_access(const GameState& s, const DiplomacyRules& r, const std::string& grantor, const std::string& grantee, int months) {
    if (auto p = pair_ok(s, grantor, grantee); !p.ok) return p;
    if (std::find(r.treaties.access_months.begin(), r.treaties.access_months.end(), months) == r.treaties.access_months.end()) return {false, "durata non prevista"};
    if (directed_treaty(s, "military_access", grantor, grantee)) return {false, "l'accesso è già concesso"};
    return {true, {}};
}

ActionResult grant_access(GameState& s, const DiplomacyRules& r, const std::string& grantor, const std::string& grantee, int months, bool record) {
    if (auto c = can_grant_access(s, r, grantor, grantee, months); !c.ok) return c;
    Treaty t;
    t.type = "military_access";
    t.a = grantor;
    t.b = grantee;
    t.until = months_after(s.today, months);
    t.cause = name_of(s, grantor) + " lascia passare gli eserciti di " + name_of(s, grantee);
    (void)sign_treaty(s, std::move(t));
    s.changes.owners = true;
    tell(s, grantor, grantee, "military_access", name_of(s, grantor) + " concede l'accesso militare a " + name_of(s, grantee) + " fino al " + date_it(months_after(s.today, months)), record);
    return {true, {}};
}

ActionResult can_revoke_access(const GameState& s, const std::string& grantor, const std::string& grantee) {
    if (!directed_treaty(s, "military_access", grantor, grantee)) return {false, "nessun accesso concesso"};
    return {true, {}};
}

ActionResult revoke_access(GameState& s, const DiplomacyRules& r, const std::string& grantor, const std::string& grantee, bool record) {
    if (auto c = can_revoke_access(s, grantor, grantee); !c.ok) return c;
    const Treaty* t = directed_treaty(s, "military_access", grantor, grantee);
    (void)record;  // the violation is always told
    (void)record_violation(s, r, t->id, "passage", grantor, grantee, "accesso militare revocato prima del termine");
    s.changes.owners = true;
    return {true, {}};
}

// --- recognition: requests and withdrawals ---------------------------------------------------------------------------------

ActionResult can_request_recognition(const GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& asker, const std::string& by) {
    if (asker.empty() || by.empty() || asker == by || !s.campaign.nation(asker) || !s.campaign.nation(by)) return {false, "serve un altro Stato"};
    if (is_dissolved(s, asker) || is_dissolved(s, by) || !alive(s, asker) || !alive(s, by)) return {false, "entrambi gli Stati devono esistere e avere province"};
    if (recognizes(s, by, asker)) return {false, name_of(s, by) + " riconosce già " + name_of(s, asker)};
    if (cooling(s, "recognition", asker, by)) return {false, "già chiesto di recente: " + name_of(s, by) + " ha rifiutato"};
    if (by == s.player) return {true, {}};  // the player answers a proposal
    if (at_war(s, asker, by)) return {false, "i due Stati sono in guerra"};
    const int o = opinion(s, r, g, by, asker).total;
    if (o < r.treaties.recognition_accept_opinion)
        return {false, name_of(s, by) + " rifiuta: la sua opinione è " + std::to_string(o) + ", servono " + std::to_string(r.treaties.recognition_accept_opinion)};
    return {true, {}};
}

ActionResult request_recognition(GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& asker, const std::string& by, bool record) {
    const ActionResult c = can_request_recognition(s, r, g, asker, by);
    if (!c.ok) {
        // A real refusal (not an impossible request) is remembered: not asked again before the cooldown.
        if (by != s.player && !recognizes(s, by, asker) && alive(s, asker) && alive(s, by) && !cooling(s, "recognition", asker, by)) {
            note_recognition(s, by, asker, "refused", c.reason, "game");
            start_cooldown(s, "recognition", asker, by, r.treaties.cooldown_refused_months);
        }
        return c;
    }
    note_recognition(s, by, asker, "requested", "richiesta di " + name_of(s, asker), "game");
    if (by == s.player) {
        if (!ask_player(s, r, "recognition", asker, by, "il riconoscimento come Stato")) return {false, "c'è già una richiesta in attesa"};
        return {true, {}};
    }
    set_recognition(s, by, asker, true, "richiesta accettata");
    tell(s, by, asker, "recognition", name_of(s, by) + " riconosce " + name_of(s, asker), record);
    return {true, {}};
}

ActionResult can_grant_recognition(const GameState& s, const std::string& by, const std::string& of) {
    if (by.empty() || of.empty() || by == of || !s.campaign.nation(by) || !s.campaign.nation(of)) return {false, "serve un altro Stato"};
    if (is_dissolved(s, of)) return {false, name_of(s, of) + " non esiste più"};
    if (recognizes(s, by, of)) return {false, name_of(s, by) + " riconosce già " + name_of(s, of)};
    return {true, {}};
}

ActionResult grant_recognition(GameState& s, const std::string& by, const std::string& of, bool record) {
    if (auto c = can_grant_recognition(s, by, of); !c.ok) return c;
    set_recognition(s, by, of, true, "riconoscimento concesso da " + name_of(s, by));
    tell(s, by, of, "recognition", name_of(s, by) + " riconosce " + name_of(s, of), record);
    return {true, {}};
}

ActionResult can_withdraw_recognition(const GameState& s, const std::string& by, const std::string& of) {
    if (by.empty() || of.empty() || by == of || !s.campaign.nation(by) || !s.campaign.nation(of)) return {false, "serve un altro Stato"};
    if (!recognizes(s, by, of)) return {false, name_of(s, by) + " non riconosce " + name_of(s, of)};
    if (allied(s, by, of)) return {false, "non si disconosce un alleato: prima rompi l'alleanza"};
    return {true, {}};
}

ActionResult withdraw_recognition(GameState& s, const DiplomacyRules& r, const std::string& by, const std::string& of, bool record) {
    if (auto c = can_withdraw_recognition(s, by, of); !c.ok) return c;
    set_recognition(s, by, of, false, "riconoscimento revocato da " + name_of(s, by));
    change_opinion(s, r, of, by, r.denounce_opinion);
    tell(s, by, of, "recognition_revoked", name_of(s, by) + " revoca il riconoscimento di " + name_of(s, of), record);
    return {true, {}};
}

// --- guarantees ------------------------------------------------------------------------------------------------------------

std::vector<std::string> guarantors_of(const GameState& s, const std::string& tag) {
    std::vector<std::string> out;
    for (const Treaty& t : s.treaties)
        if (t.type == "guarantee" && t.b == tag && (t.until == 0 || t.until > s.today)) out.push_back(t.a);
    std::sort(out.begin(), out.end());
    return out;
}

ActionResult weigh_guarantee(const GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& guaranteed, const std::string& guarantor) {
    const int o = opinion(s, r, g, guaranteed, guarantor).total;
    if (o < r.treaties.guarantee_accept_opinion)
        return {false, name_of(s, guaranteed) + " rifiuta: la sua opinione è " + std::to_string(o) + ", servono " + std::to_string(r.treaties.guarantee_accept_opinion)};
    return {true, {}};
}

ActionResult can_offer_guarantee(const GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& guarantor, const std::string& guaranteed) {
    if (auto p = pair_ok(s, guarantor, guaranteed); !p.ok) return p;
    if (directed_treaty(s, "guarantee", guarantor, guaranteed)) return {false, "la garanzia è già in vigore"};
    if (guarantees_given(s, guarantor) >= r.treaties.guarantee_max) return {false, "già " + std::to_string(r.treaties.guarantee_max) + " garanzie date: il massimo"};
    if (cooling(s, "guarantee", guarantor, guaranteed)) return {false, "già offerta di recente: " + name_of(s, guaranteed) + " ha rifiutato"};
    if (guaranteed == s.player) return {true, {}};
    return weigh_guarantee(s, r, g, guaranteed, guarantor);
}

namespace {
void sign_guarantee(GameState& s, const DiplomacyRules& r, const std::string& guarantor, const std::string& guaranteed, bool record) {
    Treaty t;
    t.type = "guarantee";
    t.a = guarantor;
    t.b = guaranteed;
    t.until = months_after(s.today, r.treaties.guarantee_months);
    t.cause = name_of(s, guarantor) + " garantisce l'indipendenza di " + name_of(s, guaranteed);
    (void)sign_treaty(s, std::move(t));
    tell(s, guarantor, guaranteed, "guarantee", name_of(s, guarantor) + " garantisce l'indipendenza di " + name_of(s, guaranteed) + " fino al " + date_it(months_after(s.today, r.treaties.guarantee_months)), record);
}
}  // namespace

ActionResult offer_guarantee(GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& guarantor, const std::string& guaranteed, bool record) {
    if (auto c = can_offer_guarantee(s, r, g, guarantor, guaranteed); !c.ok) return c;
    if (guaranteed == s.player) {
        if (!ask_player(s, r, "guarantee", guarantor, guaranteed, "di garantire la nostra indipendenza")) return {false, "c'è già un'offerta in attesa"};
        return {true, {}};
    }
    sign_guarantee(s, r, guarantor, guaranteed, record);
    return {true, {}};
}

ActionResult can_request_guarantee(const GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& asker, const std::string& guarantor) {
    if (auto p = pair_ok(s, asker, guarantor); !p.ok) return p;
    if (guarantor == s.player) return {false, "lo Stato del giocatore offre le sue garanzie dalla propria scheda"};
    if (directed_treaty(s, "guarantee", guarantor, asker)) return {false, "la garanzia è già in vigore"};
    if (guarantees_given(s, guarantor) >= r.treaties.guarantee_max) return {false, name_of(s, guarantor) + " ha già dato il massimo di garanzie"};
    if (cooling(s, "guarantee_request", asker, guarantor)) return {false, "già chiesta di recente: " + name_of(s, guarantor) + " ha rifiutato"};
    if (men_of(s, guarantor) <= men_of(s, asker)) return {false, name_of(s, guarantor) + " rifiuta: non è più forte di chi chiede protezione"};
    const int o = opinion(s, r, g, guarantor, asker).total;
    const int need = r.treaties.guarantee_accept_opinion + 20;
    if (o < need) return {false, name_of(s, guarantor) + " rifiuta: la sua opinione è " + std::to_string(o) + ", servono " + std::to_string(need)};
    return {true, {}};
}

ActionResult request_guarantee(GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& asker, const std::string& guarantor, bool record) {
    if (auto c = can_request_guarantee(s, r, g, asker, guarantor); !c.ok) return c;
    sign_guarantee(s, r, guarantor, asker, record);
    return {true, {}};
}

ActionResult can_withdraw_guarantee(const GameState& s, const std::string& guarantor, const std::string& guaranteed) {
    if (!directed_treaty(s, "guarantee", guarantor, guaranteed)) return {false, "nessuna garanzia in vigore"};
    return {true, {}};
}

ActionResult withdraw_guarantee(GameState& s, const DiplomacyRules& r, const std::string& guarantor, const std::string& guaranteed, bool record) {
    if (auto c = can_withdraw_guarantee(s, guarantor, guaranteed); !c.ok) return c;
    const Treaty* t = directed_treaty(s, "guarantee", guarantor, guaranteed);
    if (!enemies_of(s, guaranteed).empty()) {
        (void)record_violation(s, r, t->id, "guarantee", guarantor, guaranteed, "garanzia ritirata mentre lo Stato garantito è in guerra");
        return {true, {}};
    }
    (void)end_treaty(s, t->id, "terminated", "ritirata dal garante");
    change_trust(s, r.treaties, guaranteed, guarantor, r.treaties.trust_broken);
    tell(s, guarantor, guaranteed, "guarantee_ended", name_of(s, guarantor) + " ritira la garanzia a " + name_of(s, guaranteed), record);
    return {true, {}};
}

std::vector<std::string> honour_guarantees(GameState& s, const DiplomacyRules& r, const MilitaryRules& m, const std::string& attacker, const std::string& target, bool record) {
    std::vector<std::string> joined;
    const std::string date = format_iso(s.date());
    for (const std::string& g : guarantors_of(s, target)) {
        if (g == attacker || at_war(s, g, attacker)) continue;  // already fighting it (an ally of the target, a war of its own)
        const Treaty* t = directed_treaty(s, "guarantee", g, target);
        if (!t) continue;
        const ActionResult can = can_declare_war(s, m, g, attacker);
        if (!can.ok) {
            tell(s, g, target, "guarantee_prevented", name_of(s, g) + " non può difendere " + name_of(s, target) + ": " + can.reason, record);
            continue;
        }
        bool honours = g == s.player;  // the player's state follows its word, as its alliances do
        if (!honours) {
            long long side = men_of(s, attacker);
            for (const std::string& a : allies_of(s, attacker)) side += men_of(s, a);
            const long long ours = static_cast<long long>(men_of(s, g)) + men_of(s, target);
            honours = ours * 1000 >= std::max(1LL, side) * r.treaties.guarantee_honour_permille;
        }
        if (!honours) {
            (void)record_violation(s, r, t->id, "guarantee", g, target, "non difende " + name_of(s, target) + " attaccato da " + name_of(s, attacker),
                                   {"rinuncia per debolezza: le sue forze e quelle del garantito sono troppo poche"});
            continue;
        }
        open_war_record(s, m, g, attacker, "defend_ally", target);
        s.campaign.relations.push_back({"war", g, attacker, date, "game", "", "garanzia a " + name_of(s, target)});
        s.changes.owners = true;
        change_opinion(s, r, g, attacker, r.declaration_opinion / 2);
        change_trust(s, r.treaties, target, g, r.treaties.trust_honoured);
        tell(s, g, attacker, "guarantor_joins", name_of(s, g) + " entra in guerra contro " + name_of(s, attacker) + " per la garanzia data a " + name_of(s, target), record);
        if (record && !s.player.empty() && (attacker == s.player || target == s.player) && g != s.player)
            s.log.push_back({s.today, "guarantor_joins", s.player, name_of(s, g) + " entra in guerra per la garanzia a " + name_of(s, target)});
        joined.push_back(g);
    }
    return joined;
}

// --- war against the treaties ----------------------------------------------------------------------------------------------

ActionResult can_declare_war_breaking(const GameState& s, const DiplomacyRules& r, const MilitaryRules& m, const std::string& from, const std::string& to) {
    (void)r;
    if (!treaty_in_force(s, "non_aggression", from, to)) return {false, "nessun patto di non aggressione da rompere"};
    return can_declare_war(s, m, from, to, true);
}

ActionResult declare_war_breaking(GameState& s, const DiplomacyRules& r, const MilitaryRules& m, const std::string& from, const std::string& to, bool record) {
    if (auto c = can_declare_war_breaking(s, r, m, from, to); !c.ok) return c;
    const Treaty* pact = treaty_in_force(s, "non_aggression", from, to);
    std::vector<std::string> extra;
    if (auto c = s.countries.find(from); c != s.countries.end()) {
        c->second.stability += r.pact_break_stability_permille;
        extra.push_back("stabilità di " + name_of(s, from) + " " + std::to_string(r.pact_break_stability_permille / 1000));
    }
    (void)record_violation(s, r, pact->id, "no_war", from, to, "dichiarazione di guerra durante il patto di non aggressione", std::move(extra));
    return declare_war_on(s, r, m, from, to, record);
}

// --- territorial continuity ------------------------------------------------------------------------------------------------

ProvincePlace province_place(const GameState& s, const std::string& province, const std::string& tag, const std::string& other) {
    ProvincePlace place;
    if (!s.geography) return place;
    for (const std::string& n : land_neighbours(s, province))
        if (const world::ProvinceState* p = s.campaign.state(n); p && !other.empty() && p->owner == other) place.touches_other = true;
    const TerritoryShape shape = territory_shape(s, *s.geography, tag);
    const world::Nation* nation = s.campaign.nation(tag);
    const std::string capital = nation ? nation->capital : std::string();
    for (std::size_t i = 0; i < shape.parts.size(); ++i) {
        const TerritoryPart& part = shape.parts[i];
        if (!std::binary_search(part.provinces.begin(), part.provinces.end(), province)) continue;
        if (i == 0 && part.capital) {
            const auto near = land_neighbours(s, province);
            place.core = province == capital || std::find(near.begin(), near.end(), capital) != near.end();
        } else {
            place.exclave = true;
        }
        place.enclave_in_other = part.enclave && !other.empty() && part.surrounded_by == other;
        break;
    }
    return place;
}

int demand_weight(const GameState& s, const TreatyRules& q, const std::string& province, const std::string& winner, const std::string& loser) {
    if (!s.geography) return 1000;
    const ProvincePlace p = province_place(s, province, loser, winner);
    return 1000 + (p.touches_other ? q.demand_adjacent_permille : 0) + (p.enclave_in_other ? q.demand_enclave_permille : 0);
}

int cession_weight(const GameState& s, const TreatyRules& q, const std::string& province, const std::string& loser, const std::string& winner) {
    if (!s.geography) return 1000;
    const ProvincePlace p = province_place(s, province, loser, winner);
    return 1000 + (p.core ? q.cost_core_permille : 0) - (p.exclave ? q.cost_exclave_permille : 0);
}

bool guards_exclave(const GameState& s, const std::string& tag, const std::string& partner) {
    if (!s.geography) return false;
    const TerritoryShape shape = territory_shape(s, *s.geography, tag);
    for (std::size_t i = 1; i < shape.parts.size(); ++i)
        for (const std::string& id : shape.parts[i].provinces)
            for (const std::string& n : land_neighbours(s, id))
                if (const world::ProvinceState* p = s.campaign.state(n); p && p->owner == partner) return true;
    return false;
}

bool rivals(const GameState& s, const DiplomacyRules& r, const MovementGraph* g, const std::string& a, const std::string& b) {
    for (const world::Relation& x : s.campaign.relations)
        if (x.type == "rivalry" && pair_is(x.a, x.b, a, b)) return true;
    return opinion(s, r, g, a, b).total <= r.treaties.rival_opinion;
}

// --- the system ------------------------------------------------------------------------------------------------------------

void build_diplomacy(GameState& s) {
    if (s.diplomacy.built) return;
    const bool first_day = s.today == s.start_day;
    // Alliances of the campaign without their treaty: the scenario's on the first day, a save's afterwards.
    for (const world::Relation& x : s.campaign.relations) {
        if (x.type != "alliance" || treaty_in_force(s, "alliance", x.a, x.b)) continue;
        Treaty t;
        t.type = "alliance";
        t.a = x.a;
        t.b = x.b;
        t.since = relation_day(s, x.since);
        t.source = x.status == "game" ? "migration" : first_day ? "scenario" : "migration";
        t.cause = x.status == "game" ? (x.notes.empty() ? std::string("alleanza di un salvataggio precedente") : x.notes) : "alleanza documentata dallo scenario";
        (void)sign_treaty(s, std::move(t));
    }
    // Truces without their peace: the clauses were not kept, only the truce is known.
    for (const Truce& x : s.truces) {
        bool has = false;
        for (const Treaty& t : s.treaties) has = has || (t.type == "peace" && pair_is(t.a, t.b, x.a, x.b) && t.until == x.until);
        if (has) continue;
        Treaty t;
        t.type = "peace";
        t.a = x.a;
        t.b = x.b;
        t.until = x.until;
        t.source = "migration";
        t.cause = "tregua di un salvataggio precedente: le clausole della pace non sono state conservate";
        t.clauses = {{"truce", "", "", {}, 0, "nessuna guerra tra le parti fino al " + date_it(x.until), ""}};
        (void)sign_treaty(s, std::move(t));
    }
    for (Treaty& t : s.treaties) {
        if (t.clauses.empty()) t.clauses = default_clauses(t.type, t.a, t.b);
        if (t.proposed == 0) t.proposed = t.since;
    }
    // Recognitions decided before ED-3.6, from the political events of ED-3.3.
    if (s.diplomacy.recognitions.empty())
        for (const PoliticalEvent& e : s.political_events) {
            if (e.kind != "recognition" && e.kind != "recognition_refused") continue;
            s.diplomacy.recognitions.push_back({s.diplomacy.next_recognition_id++, e.day, e.predecessor, e.state, e.kind == "recognition" ? "recognized" : "refused", e.cause,
                                                "migration", 0, e.id});
        }
    s.diplomacy.built = true;
}

void install_treaties(Simulation& simulation, std::shared_ptr<const DiplomacyRules> rules) {
    GameState& s = simulation.state();
    s.diplomacy_rules = rules;
    build_diplomacy(s);
    simulation.add_system("treaties", Phase::Monthly, [rules](GameState& st, Rng&) {
        const TreatyRules& q = rules->treaties;
        if (st.months_run % static_cast<std::uint64_t>(q.trust_decay_months) == 0)
            for (auto it = st.diplomacy.trust.begin(); it != st.diplomacy.trust.end();) {
                it->second += it->second > 0 ? -1 : 1;
                it = it->second == 0 ? st.diplomacy.trust.erase(it) : std::next(it);
            }
        for (auto it = st.diplomacy.cooldowns.begin(); it != st.diplomacy.cooldowns.end();) it = it->second <= st.today ? st.diplomacy.cooldowns.erase(it) : std::next(it);
    });
}

// --- the treaty AI ---------------------------------------------------------------------------------------------------------

namespace {

std::map<std::string, std::set<std::string>> state_borders(const GameState& s, const MovementGraph& g) {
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

void think_treaties(GameState& s, const DiplomacyRules& r, const MilitaryRules& /*military*/, const PolicyRules* policy, const MovementGraph& g, Rng& rng) {
    const TreatyRules& q = r.treaties;
    std::vector<std::string> tags;
    for (const auto& [tag, c] : s.countries) {
        if (tag == s.player || !alive(s, tag) || is_dissolved(s, tag)) continue;
        if ((static_cast<int>(s.months_run % static_cast<std::uint64_t>(q.ai_every_months)) + diplomacy_turn(tag, q.ai_every_months)) % q.ai_every_months != 0) continue;
        tags.push_back(tag);
    }
    if (tags.empty()) return;
    const auto borders = state_borders(s, g);
    auto near_of = [&](const std::string& t) -> const std::set<std::string>& {
        static const std::set<std::string> none;
        const auto it = borders.find(t);
        return it == borders.end() ? none : it->second;
    };
    for (const std::string& tag : tags) {
        if (!alive(s, tag)) continue;
        const std::set<std::string>& near = near_of(tag);
        // 1. Reactions: a state wronged in the last months ends what it still has with the violator.
        for (const TreatyViolation& v : s.diplomacy.violations) {
            if (v.against != tag || s.today - v.day > 31 * q.ai_every_months) continue;
            const int ended = end_treaties_where(s, [&](const Treaty& t) { return pair_is(t.a, t.b, tag, v.by) && t.type != "peace" && t.type != "embargo"; }, "terminated",
                                                 "reazione alla violazione di " + name_of(s, v.by));
            if (ended > 0) {
                ++s.ai_diagnostics["treaty_ai:reaction"];
                tell(s, tag, v.by, "treaty_reaction", name_of(s, tag) + " chiude i suoi accordi con " + name_of(s, v.by) + " dopo la violazione");
            }
            start_cooldown(s, "alliance", tag, v.by, q.cooldown_broken_months);
        }
        // 2. An alliance that no longer holds: opinion and trust both gone, old enough, the ally at peace.
        for (const std::string& ally : allies_of(s, tag)) {
            const Treaty* t = treaty_in_force(s, "alliance", tag, ally);
            if (!t || ally == s.player || (s.today - t->since) < q.ai_alliance_min_years * 365 || !enemies_of(s, ally).empty()) continue;
            // ED-3.8: or the ally has become the threat or the rival its goal is about (sim/strategy.hpp).
            const StrategicPlan* plan = plan_of(s, tag);
            const bool turned = plan && plan->target == ally && (plan->goal == "survive" || plan->goal == "contain");
            if (!turned && (opinion(s, r, &g, tag, ally).total > q.ai_break_alliance_opinion || trust(s, tag, ally) > q.ai_break_alliance_trust)) continue;
            (void)end_alliance(s, tag, ally, "terminated", "rotta da " + name_of(s, tag) + (turned ? ": l'alleato è diventato una minaccia" : ": opinione e fiducia perdute"));
            if (turned) ++s.ai_diagnostics["treaty_ai:alliance_broken_by_goal"];
            change_opinion(s, r, ally, tag, r.alliance_break_opinion);
            change_trust(s, q, ally, tag, q.trust_broken);
            start_cooldown(s, "alliance", tag, ally, q.cooldown_broken_months);
            start_cooldown(s, "alliance", ally, tag, q.cooldown_broken_months);
            tell(s, tag, ally, "alliance_broken", name_of(s, tag) + " rompe l'alleanza con " + name_of(s, ally));
            ++s.ai_diagnostics["treaty_ai:alliance_broken"];
            break;  // one at a time
        }
        // 3. Access: at war with a state it does not touch, through a neighbour that touches it.
        for (const std::string& e : enemies_of(s, tag)) {
            if (near.count(e)) continue;
            const auto& enemy_near = near_of(e);
            for (const std::string& via : near) {
                if (!enemy_near.count(via) || directed_treaty(s, "military_access", via, tag) || at_war(s, via, tag)) continue;
                if (cooling(s, "military_access", tag, via)) continue;
                if (via == s.player) {
                    if (rng.range(0, 999) < q.ai_access_chance) (void)request_access(s, r, &g, tag, via, q.access_months.front());
                    break;
                }
                const ActionResult can = can_request_access(s, r, &g, tag, via, q.access_months.front());
                if (!can.ok) {
                    start_cooldown(s, "military_access", tag, via, q.cooldown_refused_months);
                    tell(s, via, tag, "access_refused", name_of(s, via) + " nega l'accesso militare a " + name_of(s, tag) + ": " + can.reason);
                    ++s.ai_diagnostics["treaty_ai:access_refused"];
                    continue;
                }
                if (rng.range(0, 999) >= q.ai_access_chance) continue;
                if (request_access(s, r, &g, tag, via, q.access_months.front()).ok) ++s.ai_diagnostics["treaty_ai:access_granted"];
                break;
            }
        }
        if (!enemies_of(s, tag).empty()) continue;  // the rest is for a state at peace
        // 4. Guarantee: a weak neighbour threatened by a stronger state that dislikes it.
        if (guarantees_given(s, tag) < q.guarantee_max) {
            const long long mine = std::max(1000, men_of(s, tag));
            std::string best;
            int best_score = 0;
            for (const std::string& n : near) {
                if (n == s.player || allied(s, tag, n) || directed_treaty(s, "guarantee", tag, n) || cooling(s, "guarantee", tag, n)) continue;
                const long long theirs = std::max(1000, men_of(s, n));
                if (theirs * 1000 > mine * q.ai_guarantee_weak_permille) continue;
                bool threatened = false;
                for (const std::string& t : near_of(n)) {
                    if (t == tag || allied(s, t, n)) continue;
                    if (static_cast<long long>(men_of(s, t)) * 1000 >= theirs * q.ai_guarantee_threat_permille && opinion(s, r, &g, t, n).total <= -20) threatened = true;
                }
                if (!threatened) continue;
                int score = opinion(s, r, &g, tag, n).total + (guards_exclave(s, tag, n) ? q.guarantee_enclave_bonus : 0);
                if (score > best_score) {
                    best_score = score;
                    best = n;
                }
            }
            if (!best.empty() && rng.range(0, 999) < q.ai_guarantee_chance) {
                const ActionResult made = offer_guarantee(s, r, &g, tag, best);
                if (made.ok) ++s.ai_diagnostics["treaty_ai:guarantee"];
                else start_cooldown(s, "guarantee", tag, best, q.cooldown_refused_months);
            }
        }
        // 5. Trade: an exemption with a neighbour it likes, if both agree by the rules of trade policy.
        if (policy) {
            for (const std::string& n : near) {
                if (n == s.player || trade_treaty(s, tag, n) || cooling(s, "trade_exemption", tag, n)) continue;
                if (opinion(s, r, &g, tag, n).total < r.ai_alliance_min_opinion) continue;
                if (rng.range(0, 999) >= q.ai_trade_chance) break;
                const int months = policy->treaty_months.empty() ? 60 : policy->treaty_months.front();
                const ActionResult can = can_propose_trade_treaty(s, *policy, tag, n, "trade_exemption", months);
                if (can.ok && propose_trade_treaty(s, *policy, tag, n, "trade_exemption", months).ok) ++s.ai_diagnostics["treaty_ai:trade"];
                else start_cooldown(s, "trade_exemption", tag, n, q.cooldown_refused_months);
                break;
            }
        }
    }
}

}  // namespace

void install_treaty_ai(Simulation& simulation, std::shared_ptr<const DiplomacyRules> rules, const MilitaryRules& military, const PolicyRules* policy,
                       std::shared_ptr<const MovementGraph> graph) {
    if (!graph) return;
    std::optional<PolicyRules> held_policy;
    if (policy) held_policy = *policy;
    simulation.add_system("treaty_ai", Phase::Monthly, [rules, military, held_policy, graph](GameState& s, Rng& rng) {
        think_treaties(s, *rules, military, held_policy ? &*held_policy : nullptr, *graph, rng);
    });
}

// --- invariants ------------------------------------------------------------------------------------------------------------

void check_diplomacy(const GameState& s, std::vector<std::string>& out) {
    const std::string tid = "trattato ";
    std::set<std::uint64_t> ids;
    auto check_ids = [&](const Treaty& t) {
        if (t.id == 0 || t.id >= s.next_treaty_id || !ids.insert(t.id).second) out.push_back(tid + std::to_string(t.id) + ": identificativo non valido o ripetuto");
        if (t.until != 0 && t.until < t.since) out.push_back(tid + std::to_string(t.id) + ": termine prima dell'entrata in vigore");
        // Clauses that contradict each other.
        std::set<std::string> kinds, provinces;
        for (const TreatyClause& c : t.clauses) {
            kinds.insert(c.kind);
            if (!c.party.empty() && c.party == c.other) out.push_back(tid + std::to_string(t.id) + ": clausola " + c.kind + " che lega uno Stato a se stesso");
            if (c.kind == "cede_province" || c.kind == "return_province" || c.kind == "liberate_state")
                for (const std::string& p : c.provinces)
                    if (!provinces.insert(p).second) out.push_back(tid + std::to_string(t.id) + ": la provincia " + p + " è ceduta due volte");
        }
        if (kinds.count("embargo") && (kinds.count("duty_exemption") || kinds.count("tariff_reduction"))) out.push_back(tid + std::to_string(t.id) + ": embargo e accordo commerciale insieme");
    };
    std::map<std::string, int> in_force;
    for (const Treaty& t : s.treaties) {
        check_ids(t);
        const std::string id = tid + std::to_string(t.id);
        if (t.status != "active") out.push_back(id + ": in vigore con stato " + t.status);
        // Treaties expire on the first of the month (diplomacy): until then one past its term is still legitimately in force.
        if (t.until != 0 && t.until <= to_serial({s.date().year, s.date().month, 1})) out.push_back(id + ": scaduto ma ancora in vigore");
        if (t.since > s.today || (t.proposed != 0 && t.proposed > t.since)) out.push_back(id + ": in vigore prima della firma o della proposta");  // 0: not recorded (serial days of 1444 are negative)
        for (const std::string& p : {t.a, t.b}) {
            if (!s.campaign.nation(p)) out.push_back(id + ": parte inesistente " + p);
            else if (is_dissolved(s, p)) out.push_back(id + ": parte dissolta " + p);
        }
        if (needs_recognition().count(t.type) && (!recognizes(s, t.a, t.b) || !recognizes(s, t.b, t.a)))
            out.push_back(id + ": " + t.type + " tra " + t.a + " e " + t.b + " senza riconoscimento reciproco");
        const std::string key = t.type + ":" + (directed_types().count(t.type) ? t.a + ">" + t.b : std::min(t.a, t.b) + "|" + std::max(t.a, t.b));
        if (t.type != "peace" && ++in_force[key] > 1) out.push_back(id + ": doppio trattato " + key);
    }
    for (const Treaty& t : s.diplomacy.archive) {
        check_ids(t);
        if (t.status == "active" || t.ended == 0) out.push_back(tid + std::to_string(t.id) + ": archiviato senza fine");
    }
    // Alliances: the relation and its treaty, together.
    for (const world::Relation& x : s.campaign.relations) {
        if (x.type != "alliance") continue;
        if (!s.campaign.nation(x.a) || !s.campaign.nation(x.b)) out.push_back("alleanza con uno Stato inesistente: " + x.a + " " + x.b);
        if (s.diplomacy.built && !treaty_in_force(s, "alliance", x.a, x.b)) out.push_back("alleanza " + x.a + "-" + x.b + " senza trattato");
    }
    for (const Treaty& t : s.treaties) {
        if (t.type == "alliance") {
            bool rel = false;
            for (const world::Relation& x : s.campaign.relations) rel = rel || (x.type == "alliance" && pair_is(x.a, x.b, t.a, t.b));
            if (!rel) out.push_back(tid + std::to_string(t.id) + ": alleanza in vigore senza la relazione");
        } else if (t.type == "peace") {
            bool truce = false;
            for (const Truce& x : s.truces) truce = truce || (pair_is(x.a, x.b, t.a, t.b) && x.until == t.until);
            if (!truce) out.push_back(tid + std::to_string(t.id) + ": pace in vigore senza tregua");
            // Territorial clauses went through transfer_provinces: the chronology has the cession.
            if (t.source == "game")
                for (const TreatyClause& c : t.clauses) {
                    if (c.kind != "cede_province" && c.kind != "return_province" && c.kind != "liberate_state") continue;
                    for (const std::string& p : c.provinces) {
                        bool seen = false;
                        for (auto e = s.territory.events.rbegin(); e != s.territory.events.rend() && !seen && e->day >= t.since; ++e)
                            for (const TerritorialChange& ch : e->changes) seen = seen || (ch.province == p && ch.owner_before != ch.owner_after);
                        if (!seen && s.territory.built) out.push_back(tid + std::to_string(t.id) + ": cessione di " + p + " senza trasferimento registrato");
                    }
                }
        }
    }
    for (const Truce& x : s.truces) {
        bool has = false;
        for (const Treaty& t : s.treaties) has = has || (t.type == "peace" && pair_is(t.a, t.b, x.a, x.b) && t.until == x.until);
        if (!has && s.diplomacy.built) out.push_back("tregua " + x.a + "-" + x.b + " senza trattato di pace");
    }
    // Violations name an existing treaty and one of its clauses.
    for (const TreatyViolation& v : s.diplomacy.violations) {
        const Treaty* t = find_treaty(s, v.treaty);
        if (!t) {
            if (s.diplomacy.archive.size() < DiplomacyState::kArchiveMax) out.push_back("violazione " + std::to_string(v.id) + ": trattato inesistente " + std::to_string(v.treaty));
            continue;
        }
        bool clause = false;
        for (const TreatyClause& c : t->clauses) clause = clause || c.kind == v.clause;
        if (!clause) out.push_back("violazione " + std::to_string(v.id) + ": clausola " + v.clause + " assente dal trattato " + std::to_string(v.treaty));
    }
    // Recognition: coherent lists, a decision is never about oneself, an unrecognised state still exists.
    for (const auto& [tag, id] : s.identities) {
        for (const std::string& by : id.recognized_by)
            if (std::binary_search(id.refused_by.begin(), id.refused_by.end(), by)) out.push_back("Stato " + tag + ": riconosciuto e non riconosciuto da " + by);
        if ((std::binary_search(id.recognized_by.begin(), id.recognized_by.end(), tag)) || std::binary_search(id.refused_by.begin(), id.refused_by.end(), tag))
            out.push_back("Stato " + tag + ": giudica se stesso");
        if (id.dynamic && id.dissolved == 0 && !s.campaign.nation(tag)) out.push_back("Stato " + tag + ": dinamico e non dissolto, ma assente dal registro");
    }
    for (const RecognitionRecord& r : s.diplomacy.recognitions)
        if (r.by == r.of || r.by.empty() || r.of.empty()) out.push_back("riconoscimento " + std::to_string(r.id) + ": autore o destinatario non validi");
    // Proposals: never twice, never while cooling.
    std::set<std::string> pending;
    for (const Proposal& p : s.proposals) {
        const std::string key = p.kind + ":" + p.from + ">" + p.to;
        if (!pending.insert(key).second) out.push_back("proposta doppia " + key);
        if (cooling(s, p.kind, p.from, p.to)) out.push_back("proposta " + key + " durante il periodo di attesa");
    }
}

}  // namespace aeternum::sim

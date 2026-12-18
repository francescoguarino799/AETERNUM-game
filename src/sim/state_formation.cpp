#include "sim/state_formation.hpp"

#include <algorithm>
#include <fstream>
#include <functional>
#include <limits>
#include <nlohmann/json.hpp>
#include <set>

#include "sim/currency.hpp"
#include "sim/invariants.hpp"
#include "sim/political_events.hpp"
#include "sim/rebels.hpp"
#include "sim/territory.hpp"
#include "sim/treaties.hpp"
#include "sim/war_peace.hpp"

namespace aeternum::sim {

using nlohmann::json;

int StateRules::get(const std::map<std::string, int>& m, const std::string& key) const {
    const auto it = m.find(key);
    return it == m.end() ? 0 : it->second;
}

namespace {

void read_ints(const json& j, std::map<std::string, int>& out) {
    for (const auto& [k, v] : j.items())
        if (!k.starts_with("$") && v.is_number_integer()) out[k] = v.get<int>();
}

}  // namespace

std::optional<StateRules> load_state_rules(const std::filesystem::path& file, geo::IssueLog& log) {
    std::ifstream in(file);
    if (!in) {
        log.error("states.missing", file.generic_string() + ": file mancante");
        return std::nullopt;
    }
    try {
        const json j = json::parse(in);
        StateRules r;
        r.update_months = std::max(1, j.value("update_months", 1));
        r.tag_prefix = j.value("tag_prefix", std::string("N"));
        read_ints(j.at("founding"), r.founding);
        read_ints(j.at("predecessor_ai"), r.predecessor_ai);
        read_ints(j.at("capital"), r.capital);
        read_ints(j.at("recognition"), r.recognition);
        read_ints(j.at("dissolution"), r.dissolution);
        read_ints(j.at("restoration"), r.restoration);
        read_ints(j.at("collapse"), r.collapse);
        for (const auto& [id, n] : j.at("names").items())
            if (!id.starts_with("$")) r.names[id] = {n.at("official").get<std::string>(), n.at("title").get<std::string>()};
        r.with_leader = j.at("regimes").value("with_leader", r.with_leader);
        r.without_leader = j.at("regimes").value("without_leader", r.without_leader);
        for (const json& c : j.at("colors")) {
            const auto v = c.get<std::vector<int>>();
            if (v.size() != 3) throw std::runtime_error("ogni colore ha tre componenti");
            r.colors.push_back({static_cast<std::uint8_t>(std::clamp(v[0], 0, 255)), static_cast<std::uint8_t>(std::clamp(v[1], 0, 255)),
                                static_cast<std::uint8_t>(std::clamp(v[2], 0, 255))});
        }
        bool ok = !r.colors.empty() && !r.tag_prefix.empty();
        if (!ok) log.error("states.invalid", file.generic_string() + ": servono un prefisso dei tag e almeno un colore");
        for (const char* key : {"min_provinces", "control_share", "min_organization", "support_from", "autonomy_months", "declaration_discontent", "treasury_share",
                                "militia_per_province", "militia_max", "truce_months", "independence_relief"})
            if (!r.founding.count(key)) {
                log.error("states.invalid", file.generic_string() + ": manca founding." + key);
                ok = false;
            }
        for (const char* key : {"provisional", "republic", "monarchy", "union"})
            if (!r.names.count(key) || r.names.at(key).official.find("{place}") == std::string::npos) {
                log.error("states.invalid", file.generic_string() + ": names." + key + " deve contenere {place}");
                ok = false;
            }
        if (!ok) return std::nullopt;
        return r;
    } catch (const std::exception& e) {
        log.error("states.invalid", file.generic_string() + ": " + e.what());
        return std::nullopt;
    }
}

namespace {

// --- small helpers -------------------------------------------------------------------------------------------------

std::string name_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

world::Nation* nation_mut(GameState& s, const std::string& tag) {
    for (world::Nation& n : s.campaign.nations)
        if (n.tag == tag) return &n;
    return nullptr;
}

// A treasury of `from` passed to `to`, in `to`'s currency (ED-3.9). Phase 4.1: the same currency passes whole; through
// the money of account it would be rounded twice and could change by a few units.
Money treasury_for(const GameState& s, const std::string& from, const std::string& to, Money national) {
    if (currency_of(s, from) == currency_of(s, to)) return national;
    return to_national(s, to, to_account(s, from, national));
}

// The name of the place on the world map (ED-3.9: "Navarra", not "Esp Navarra"); without a map, the id in words:
// "san_marino" -> "San Marino".
std::string place_name(const GameState& s, const std::string& id) {
    if (s.place_names)
        if (const auto it = s.place_names->find(id); it != s.place_names->end()) return it->second;
    std::string out = id;
    bool start = true;
    for (char& ch : out) {
        if (ch == '_' || ch == '-') {
            ch = ' ';
            start = true;
            continue;
        }
        if (start && ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
        start = false;
    }
    return out;
}

std::string replace_place(std::string pattern, const std::string& place) {
    if (const auto at = pattern.find("{place}"); at != std::string::npos) pattern.replace(at, 7, place);
    return pattern;
}

int dev(const GameState& s, const std::string& province) {
    const auto it = s.provinces.find(province);
    return it == s.provinces.end() ? 0 : it->second.development;
}

std::vector<std::string> owned_by(const GameState& s, const std::string& tag) {
    std::vector<std::string> out;
    for (const auto& [id, p] : s.campaign.provinces)
        if (p.owner == tag) out.push_back(id);
    return out;
}

const std::string& holder(const world::ProvinceState& p) { return p.controller.empty() ? p.owner : p.controller; }

std::string join(const std::vector<std::string>& v) {
    std::string out;
    for (const std::string& x : v) out += (out.empty() ? "" : ", ") + x;
    return out;
}

void add_sorted(std::vector<std::string>& v, const std::string& x) {
    if (std::find(v.begin(), v.end(), x) == v.end()) {
        v.push_back(x);
        std::sort(v.begin(), v.end());
    }
}
void remove_value(std::vector<std::string>& v, const std::string& x) { v.erase(std::remove(v.begin(), v.end(), x), v.end()); }

PoliticalEvent state_event(const GameState& s, const std::string& tag, const std::string& kind, const std::string& source, const std::string& cause) {
    PoliticalEvent e;
    e.state = tag;
    e.kind = kind;
    e.source = source;
    e.cause = cause;
    if (const auto id = s.identities.find(tag); id != s.identities.end()) e.government_before = e.government_after = id->second.government;
    if (const world::Nation* n = s.campaign.nation(tag)) e.capital_before = e.capital_after = n->capital;
    return e;
}

void record(GameState& s, PoliticalEvent e, const std::string& log_kind, const std::string& text) {
    std::sort(e.provinces.begin(), e.provinces.end());
    const std::string tag = e.state;
    record_political_event(s, std::move(e));
    s.log.push_back({s.today, log_kind, tag, text});
}

// Runs a change of the world as one transaction: the state is copied first; if the change fails, or leaves the world
// breaking an invariant it did not break before, the copy comes back and nothing of the change remains.
ChangeResult transaction(GameState& s, const std::function<ChangeResult()>& change) {
    const std::vector<std::string> before = check_invariants(s, 500);
    GameState backup = s;
    ChangeResult r = change();
    if (r.ok) {
        const std::set<std::string> known(before.begin(), before.end());
        for (const std::string& v : check_invariants(s, 500))
            if (!known.count(v)) {
                r = {false, "l'operazione lascerebbe il mondo incoerente (" + v + "): annullata", {}, {}};
                break;
            }
    }
    if (!r.ok) s = std::move(backup);
    return r;
}

// Colours of the states around `provinces` (and of the old state): the new colour is the farthest from all of them.
std::array<std::uint8_t, 3> pick_color(const GameState& s, const StateContext& c, const std::string& from, const std::vector<std::string>& provinces, int skip = -1) {
    std::vector<std::array<std::uint8_t, 3>> near;
    if (const world::Nation* n = s.campaign.nation(from)) near.push_back(n->color);
    if (c.graph) {
        std::set<std::string> tags;
        for (const std::string& p : provinces) {
            const int v = c.graph->index(p);
            if (v < 0) continue;
            for (const int w : c.graph->neighbours(v))
                if (const world::ProvinceState* q = s.campaign.state(c.graph->id(w)); q && !q->owner.empty()) tags.insert(q->owner);
        }
        for (const std::string& t : tags)
            if (const world::Nation* n = s.campaign.nation(t)) near.push_back(n->color);
    }
    for (const auto& [tag, id] : s.identities)
        if (id.dynamic && id.dissolved == 0)
            if (const world::Nation* n = s.campaign.nation(tag)) near.push_back(n->color);
    int best = 0;
    long best_d = -1;
    const auto& palette = c.rules->colors;
    for (std::size_t i = 0; i < palette.size(); ++i) {
        if (static_cast<int>(i) == skip) continue;
        long d = 1L << 30;
        for (const auto& x : near) {
            long e = 0;
            for (int k = 0; k < 3; ++k) {
                const long diff = static_cast<long>(palette[i][static_cast<std::size_t>(k)]) - static_cast<long>(x[static_cast<std::size_t>(k)]);
                e += diff * diff;
            }
            d = std::min(d, e);
        }
        if (d > best_d) {
            best_d = d;
            best = static_cast<int>(i);
        }
    }
    return palette[static_cast<std::size_t>(best)];
}

bool alive_character(const GameState& s, std::uint64_t id) {
    const auto it = s.characters.find(id);
    return id != 0 && it != s.characters.end() && it->second.alive();
}

bool rules_ready(const StateContext& c) { return c.rules && c.politics && c.dynasty; }

// The armies of `tag` (or a rebel side) standing in a battle with `other`: taken out of it (the battle ends if a side
// is left empty), as a peace does.
void end_battles_between(GameState& s, const std::string& a, const std::string& b) {
    for (auto it = s.battles.begin(); it != s.battles.end();) {
        const Battle& bt = it->second;
        if ((bt.attacker == a && bt.defender == b) || (bt.attacker == b && bt.defender == a)) {
            for (const std::uint64_t x : bt.attackers)
                if (s.armies.count(x)) s.armies.at(x).battle = 0;
            for (const std::uint64_t x : bt.defenders)
                if (s.armies.count(x)) s.armies.at(x).battle = 0;
            it = s.battles.erase(it);
        } else {
            ++it;
        }
    }
}

// Recruitments of `tag` in provinces no longer its own: cancelled (half refunded by the rules of sim/military when the
// economy is known, otherwise simply dropped).
void cancel_recruitments_outside(GameState& s, const StateContext& c, const std::string& tag) {
    std::vector<std::uint64_t> gone;
    for (const auto& [id, r] : s.recruitments)
        if (r.owner == tag)
            if (const world::ProvinceState* p = s.campaign.state(r.province); !p || p->owner != tag) gone.push_back(id);
    for (const std::uint64_t id : gone) {
        if (c.economy) (void)cancel_recruitment(s, *c.economy, id, false);
        else s.recruitments.erase(id);
    }
}

// The province changes owner: recorded in its history; the controller goes to the new owner (or stays with a foreign
// state at war with it); occupations, sieges and the old cession end.
// ED-3.5: through the one transfer of sovereignty (sim/territory); the capitals are the callers' (relocate_capital).
void move_province(GameState& s, const std::string& id, const std::string& to, const std::string& side) {
    TransferRequest q;
    q.provinces = {id};
    q.to = to;
    q.keep_foreign_enemy = true;
    q.side = side;
    q.cession = CessionMark::Clear;
    q.move_capitals = false;
    (void)transfer_provinces(s, q);
}

// A state that just lost its last province: the day is kept, the event recorded (exile with a living ruler).
void note_landless(GameState& s, const std::string& tag, const std::string& cause, const std::string& source) {
    StateIdentity& id = s.identities[tag];
    if (id.dissolved != 0 || id.landless_since != 0) return;
    id.landless_since = s.today;
    const auto court = s.courts.find(tag);
    const bool exile = court != s.courts.end() && alive_character(s, court->second.ruler);
    PoliticalEvent e = state_event(s, tag, exile ? "exile" : "territory_lost", source, cause);
    e.consequences = {exile ? "il governo va in esilio: lo Stato continua senza territorio" : "lo Stato resta senza territorio, non dissolto"};
    record(s, std::move(e), exile ? "state_exile" : "state_landless",
           name_of(s, tag) + (exile ? " perde l'ultima provincia: il suo governo va in esilio" : " perde l'ultima provincia: resta senza territorio"));
}

std::uint64_t ruler_of_court(const GameState& s, const std::string& tag) {
    const auto c = s.courts.find(tag);
    return c == s.courts.end() ? 0 : c->second.ruler;
}

}  // namespace

// --- queries -------------------------------------------------------------------------------------------------------

std::string new_state_tag(const GameState& s) {
    std::uint64_t n = std::max<std::uint64_t>(1, s.next_state_number);
    for (;; ++n) {
        std::string digits = std::to_string(n);
        if (digits.size() < 3) digits.insert(0, 3 - digits.size(), '0');
        const std::string tag = "N" + digits;
        if (!s.campaign.nation(tag)) return tag;
    }
}

std::string state_status(const GameState& s, const std::string& tag) { return existence(s, tag); }

std::vector<std::string> dynamic_states(const GameState& s) {
    std::vector<std::string> out;
    for (const auto& [tag, id] : s.identities)
        if (id.dynamic) out.push_back(tag);
    return out;
}

std::vector<std::string> dissolved_states(const GameState& s) {
    std::vector<std::string> out;
    for (const auto& [tag, id] : s.identities)
        if (id.dissolved != 0) out.push_back(tag);
    return out;
}

std::vector<std::string> states_named(const GameState& s, const std::string& name) {
    std::vector<std::string> out;
    for (const world::Nation& n : s.campaign.nations) {
        bool hit = n.name == name;
        if (const auto id = s.identities.find(n.tag); id != s.identities.end()) {
            hit = hit || id->second.short_name == name;
            for (const StateName& x : id->second.names) hit = hit || x.official == name || x.short_name == name;
        }
        if (hit) out.push_back(n.tag);
    }
    return out;
}

std::vector<std::string> states_of_origin(const GameState& s, const std::string& origin) {
    std::vector<std::string> out;
    for (const auto& [tag, id] : s.identities)
        if (id.dynamic && id.origin == origin) out.push_back(tag);
    return out;
}

std::vector<std::string> former_territory(const GameState& s, const std::string& tag) {
    std::vector<std::string> out;
    for (const auto& [id, t] : s.province_history)
        for (const ProvinceChange& ch : t.changes)
            if (ch.kind == "owner" && (ch.from == tag || ch.to == tag)) {
                out.push_back(id);
                break;
            }
    return out;
}

std::vector<const PoliticalEvent*> state_chronicle(const GameState& s, const std::string& tag) {
    std::set<std::string> tags{tag};
    std::set<std::uint64_t> movements;
    if (const auto id = s.identities.find(tag); id != s.identities.end()) {
        if (id->second.origin_movement != 0) movements.insert(id->second.origin_movement);
        for (const std::string& p : id->second.predecessors) tags.insert(p);
    }
    std::vector<const PoliticalEvent*> out;
    for (const PoliticalEvent& e : s.political_events) {
        const bool about = (tags.count(e.state) && (e.state == tag || e.movement != 0 || !e.successors.empty() || e.predecessor == tag ||
                                                    std::find(e.successors.begin(), e.successors.end(), tag) != e.successors.end())) ||
                           (e.movement != 0 && movements.count(e.movement)) || e.predecessor == tag;
        if (about) out.push_back(&e);
    }
    return out;
}

std::string origin_name(const std::string& o) {
    static const std::map<std::string, std::string> names{{"independence", "movimento indipendentista vittorioso"}, {"civil_war", "guerra civile per l'indipendenza"},
                                                          {"secession", "secessione di una regione autonoma"}, {"fragmentation", "frammentazione di uno Stato"},
                                                          {"successor", "Stato successore"}, {"unification", "unificazione"}, {"restoration", "restaurazione"}};
    const auto it = names.find(o);
    return it == names.end() ? (o.empty() ? std::string("Stato dello scenario") : o) : it->second;
}

std::string status_name(const std::string& st) {
    if (st == "exists") return "esistente";
    if (st == "exile") return "in esilio";
    if (st == "without_territory") return "senza territorio";
    if (st == "dissolved") return "dissolto";
    return st;
}

std::string continuity_name(const std::string& c) {
    if (c == "new") return "nuovo Stato";
    if (c == "continuing") return "continua lo Stato precedente";
    if (c == "restored") return "restaura uno Stato dissolto";
    if (c == "claimed") return "rivendica la continuità";
    return c.empty() ? std::string("Stato dello scenario") : c;
}

// --- recognition ---------------------------------------------------------------------------------------------------

bool recognizes(const GameState& s, const std::string& by, const std::string& tag) {
    if (by == tag) return true;
    const auto id = s.identities.find(tag);
    if (id == s.identities.end()) return true;
    // ED-3.6: a state of the scenario is recognised by all but those who withdrew their recognition explicitly.
    if (!id->second.dynamic) return !std::binary_search(id->second.refused_by.begin(), id->second.refused_by.end(), by);
    return std::binary_search(id->second.recognized_by.begin(), id->second.recognized_by.end(), by);
}

void set_recognition(GameState& s, const std::string& by, const std::string& tag, bool yes, const std::string& cause) {
    if (by == tag) return;
    const auto found = s.identities.find(tag);
    const bool dynamic = found != s.identities.end() && found->second.dynamic;
    bool had = false;
    if (dynamic) {
        StateIdentity& id = found->second;
        had = std::binary_search(id.recognized_by.begin(), id.recognized_by.end(), by);
        const bool refused = std::binary_search(id.refused_by.begin(), id.refused_by.end(), by);
        if (yes == had && (yes || refused)) return;
        if (yes) {
            add_sorted(id.recognized_by, by);
            remove_value(id.refused_by, by);
        } else {
            add_sorted(id.refused_by, by);
            remove_value(id.recognized_by, by);
        }
    } else {
        // ED-3.6: for a state of the scenario only an explicit withdrawal is written (refused_by), and its restoration.
        had = recognizes(s, by, tag);
        if (yes == had) return;
        StateIdentity& id = s.identities[tag];
        if (yes) remove_value(id.refused_by, by);
        else add_sorted(id.refused_by, by);
    }
    PoliticalEvent e = state_event(s, tag, yes ? "recognition" : "recognition_refused", "treaty", cause);
    e.predecessor = by;  // the state that decides
    e.outcome = yes ? "riconosciuto" : "non riconosciuto";
    record(s, std::move(e), yes ? "state_recognized" : "state_not_recognized",
           name_of(s, by) + (yes ? " riconosce " : " non riconosce ") + name_of(s, tag) + (cause.empty() ? "" : ": " + cause));
    // ED-3.6: the chronology of recognition, and the treaties that need it end when it is withdrawn.
    const std::uint64_t event = s.political_events.empty() ? 0 : s.political_events.back().id;
    note_recognition(s, by, tag, yes ? "recognized" : (had ? "revoked" : "refused"), cause, "game", 0, event);
    if (!yes) (void)annul_for_recognition(s, by, tag);
}

// --- capitals ------------------------------------------------------------------------------------------------------

std::string choose_capital(const GameState& s, const StateRules& r, const std::string& tag, const std::vector<std::string>& provinces, const std::string& origin,
                           const std::string& side, const std::string& restores) {
    std::string old_capital;
    if (const world::Nation* n = restores.empty() ? nullptr : s.campaign.nation(restores)) old_capital = n->capital;
    if (old_capital.empty() && !restores.empty())
        if (const auto id = s.identities.find(restores); id != s.identities.end())
            for (const PoliticalEvent& e : s.political_events)
                if (e.state == restores && !e.capital_before.empty()) old_capital = e.capital_before;  // the last capital it had
    std::string best;
    int best_score = -1;
    for (const std::string& p : provinces) {
        const world::ProvinceState* ps = s.campaign.state(p);
        if (!ps) continue;
        const std::string& h = holder(*ps);
        if (!(h == tag || h == ps->owner || (!side.empty() && h == side))) continue;  // held by an enemy: no seat of government
        int score = dev(s, p) * r.get(r.capital, "development_weight");
        if (p == origin) score += r.get(r.capital, "origin_bonus");
        if (!side.empty() && h == side) score += r.get(r.capital, "held_bonus");
        if (!old_capital.empty() && p == old_capital) score += r.get(r.capital, "former_capital_bonus");
        if (score > best_score) {
            best_score = score;
            best = p;
        }
    }
    return best;
}

bool relocate_capital(GameState& s, const std::string& tag, const std::string& cause, const std::string& source) {
    world::Nation* n = nation_mut(s, tag);
    if (!n) return false;
    if (!n->capital.empty())
        if (const world::ProvinceState* p = s.campaign.state(n->capital); p && p->owner == tag) return false;  // still its own
    std::string best;
    int best_dev = -1;
    for (const auto& [id, p] : s.campaign.provinces)
        if (p.owner == tag && dev(s, id) > best_dev) {
            best_dev = dev(s, id);
            best = id;
        }
    const std::string before = n->capital;
    if (best == before) return false;
    n->capital = best;
    n->capital_name = best.empty() ? std::string() : place_name(s, best);
    n->capital_note = best.empty() ? "nessuna capitale: lo Stato non ha più province" : "capitale trasferita: " + cause;
    if (const auto crown = s.crowns.find(tag); crown != s.crowns.end() && crown->second.seat == before) crown->second.seat.clear();
    note_capital_move(s, tag, before, best, cause);  // ED-3.5
    PoliticalEvent e = state_event(s, tag, "capital_moved", source, cause);
    e.capital_before = before;
    e.capital_after = best;
    e.consequences = {best.empty() ? "nessuna capitale" : "la capitale passa a " + place_name(s, best)};
    record(s, std::move(e), "capital_moved",
           name_of(s, tag) + (best.empty() ? " non ha più una capitale" : " sposta la capitale a " + place_name(s, best)) + (before.empty() ? "" : " (era " + place_name(s, before) + ")"));
    s.changes.owners = true;
    return true;
}

// --- founding ------------------------------------------------------------------------------------------------------

FoundingPlan plan_founding(const GameState& s, const StateContext& c, const FoundingRequest& q) {
    FoundingPlan p;
    auto refuse = [&p](const std::string& why) {
        p.ok = false;
        p.reason = why;
        return p;
    };
    if (!rules_ready(c)) return refuse("regole degli Stati, della politica o delle dinastie non caricate");
    const StateRules& r = *c.rules;
    const world::Nation* from = s.campaign.nation(q.from);
    if (!from) return refuse("Stato di origine sconosciuto: " + q.from);
    if (is_dissolved(s, q.from)) return refuse(from->name + " è dissolto");
    // Territory: every province once, all of the old state, enough of them, and not all of it unless it breaks up.
    std::vector<std::string> provinces = q.provinces;
    std::sort(provinces.begin(), provinces.end());
    provinces.erase(std::unique(provinces.begin(), provinces.end()), provinces.end());
    if (provinces.size() != q.provinces.size()) return refuse("una provincia compare due volte nella richiesta");
    const bool breakup = q.origin == "fragmentation" || q.origin == "successor" || q.origin == "unification" || q.source == "dissolution";
    const int min_provinces = breakup ? 1 : std::max(1, r.get(r.founding, "min_provinces"));
    if (static_cast<int>(provinces.size()) < min_provinces) return refuse("territorio insufficiente: servono almeno " + std::to_string(min_provinces) + " province");
    for (const std::string& id : provinces) {
        const world::ProvinceState* ps = s.campaign.state(id);
        if (!ps) return refuse("provincia inesistente: " + id);
        if (ps->owner != q.from) return refuse(place_name(s, id) + " non appartiene a " + from->name);
    }
    const auto all = owned_by(s, q.from);
    if (!breakup && provinces.size() >= all.size()) return refuse(from->name + " perderebbe tutto il suo territorio: non è una secessione");
    for (const std::string& id : q.contested) {
        const world::ProvinceState* ps = s.campaign.state(id);
        if (!ps || ps->owner != q.from) return refuse("provincia contesa non valida: " + id);
        if (std::binary_search(provinces.begin(), provinces.end(), id)) return refuse(place_name(s, id) + " è insieme assegnata e contesa");
    }
    for (const std::uint64_t a : q.armies) {
        const auto it = s.armies.find(a);
        if (it == s.armies.end() || it->second.owner != q.from) return refuse("esercito non di " + from->name + ": " + std::to_string(a));
    }
    if (!q.restores.empty()) {
        const auto rid = s.identities.find(q.restores);
        if (rid == s.identities.end() || rid->second.dissolved == 0) return refuse("si restaura solo uno Stato dissolto");
    }
    if (q.recognized_by_predecessor && q.war_with_predecessor) return refuse("lo Stato di origine non può insieme riconoscere e combattere il nuovo Stato");
    // Connected territory (with the graph): a state in pieces is no state.
    if (c.graph && provinces.size() > 1) {
        std::set<std::string> left(provinces.begin(), provinces.end());
        std::vector<std::string> stack{provinces.front()};
        left.erase(provinces.front());
        while (!stack.empty()) {
            const std::string at = stack.back();
            stack.pop_back();
            const int v = c.graph->index(at);
            if (v < 0) continue;
            for (const int w : c.graph->neighbours(v)) {
                const std::string& next = c.graph->id(w);
                if (left.erase(next)) stack.push_back(next);
            }
        }
        if (!left.empty() && !breakup) return refuse("territorio non contiguo: " + place_name(s, *left.begin()) + " è separata dalle altre province");
    }
    const RebelMovement* m = nullptr;
    if (q.movement != 0) {
        const auto it = s.movements.find(q.movement);
        if (it == s.movements.end()) return refuse("movimento inesistente");
        m = &it->second;
        if (m->state != q.from) return refuse("il movimento non è di " + from->name);
        for (const auto& [tag, id] : s.identities)
            if (id.origin_movement == q.movement) return refuse("il movimento ha già fondato " + name_of(s, tag));
    }
    // Leader: a living person, not the ruler of a state.
    p.leader = q.leader != 0 ? q.leader : (m ? m->leader : 0);
    if (p.leader != 0) {
        if (!alive_character(s, p.leader)) p.leader = 0;
        else
            for (const auto& [tag, court] : s.courts)
                if (court.ruler == p.leader) p.leader = 0;
    }
    p.tag = new_state_tag(s);
    p.provinces = provinces;
    p.contested = q.contested;
    std::sort(p.contested.begin(), p.contested.end());
    const std::string side = m ? m->side() : std::string();
    if (!q.capital.empty()) {
        if (!std::binary_search(provinces.begin(), provinces.end(), q.capital)) return refuse("la capitale deve essere una provincia del nuovo Stato");
        const world::ProvinceState* ps = s.campaign.state(q.capital);
        const std::string& h = holder(*ps);
        if (h != q.from && h != side) return refuse("la capitale " + place_name(s, q.capital) + " è in mano a " + name_of(s, h));
        p.capital = q.capital;
    } else {
        p.capital = choose_capital(s, r, p.tag, provinces, m ? m->origin : std::string(), side, q.restores);
    }
    if (p.capital.empty()) return refuse("nessuna capitale possibile: ogni provincia è in mano a un nemico");
    // Name: given, the restored state's, or made by the rules (said to be made).
    const std::string place = place_name(s, p.capital);
    if (!q.name.empty()) {
        p.name = q.name;
        p.short_name = q.short_name.empty() ? place : q.short_name;
        p.title = q.title;
        p.name_kind = q.name_kind.empty() ? "generated" : q.name_kind;
    } else if (!q.restores.empty()) {
        const world::Nation* old = s.campaign.nation(q.restores);
        const StateIdentity& oid = s.identities.at(q.restores);
        p.name = old ? old->name : q.restores;
        p.short_name = oid.short_name;
        p.title = oid.title;
        p.name_kind = oid.name_kind.empty() ? "historical" : oid.name_kind;  // the scenario's names are the dataset's
    } else {
        const char* pattern = q.origin == "unification" ? "union" : p.leader != 0 ? "monarchy" : (q.source == "agreement" || q.source == "treaty" || q.source == "dissolution" || q.source == "collapse") ? "republic" : "provisional";
        const StateNamePattern& np = r.names.at(pattern);
        p.name = replace_place(np.official, place);
        p.short_name = place;
        p.title = np.title;
        p.name_kind = "generated";
        // Two living states never bear the same name: the second takes the name of its movement's origin, then a number.
        auto taken = [&](const std::string& n) {
            for (const std::string& t : states_named(s, n))
                if (!is_dissolved(s, t)) return true;
            return false;
        };
        if (taken(p.name) && m && !m->origin.empty() && m->origin != p.capital) p.name = replace_place(np.official, place_name(s, m->origin));
        for (int k = 2; taken(p.name) && k < 100; ++k) p.name = replace_place(np.official, place) + " (" + std::to_string(k) + ")";
    }
    p.regime_entity = p.leader != 0 ? r.with_leader : "republic";
    if (q.origin == "unification") p.regime_entity = from->entity_type.empty() ? r.with_leader : from->entity_type;
    p.color = pick_color(s, c, q.from, provinces);
    const auto& palette = r.colors;
    for (std::size_t i = 0; i < palette.size(); ++i)
        if (palette[i] == p.color) p.second = palette[(i + palette.size() / 2) % palette.size()];
    p.ok = true;
    return p;
}

namespace {

// Militia of a region that declares itself (founding.militia_*): regiments of infantry at the capital, from its provinces.
void raise_militia(GameState& s, const StateContext& c, const std::string& tag, const std::string& capital, int provinces) {
    if (!c.military) return;
    const UnitType* u = c.military->unit("infantry");
    if (!u) return;
    const int n = std::min(c.rules->get(c.rules->founding, "militia_max"), provinces * c.rules->get(c.rules->founding, "militia_per_province"));
    if (n <= 0) return;
    Army a;
    a.id = s.next_army_id++;
    a.owner = tag;
    a.province = capital;
    a.arrived = s.today;
    a.km_per_day = u->km_per_day;
    for (int i = 0; i < n; ++i) {
        Regiment reg;
        reg.id = s.next_regiment_id++;
        reg.type = u->id;
        reg.men = reg.max_men = u->men;
        reg.morale = reg.max_morale = u->morale;
        reg.km_per_day = u->km_per_day;
        a.regiments.push_back(reg);
    }
    s.armies.emplace(a.id, std::move(a));
}

ChangeResult commit_founding(GameState& s, const StateContext& c, const FoundingRequest& q, const FoundingPlan& p) {
    const StateRules& r = *c.rules;
    const std::string tag = p.tag, from = q.from;
    const world::Nation fromn = *s.campaign.nation(from);
    RebelMovement* m = q.movement != 0 ? &s.movements.at(q.movement) : nullptr;
    const std::string side = m ? m->side() : std::string();
    const std::string from_capital = fromn.capital;
    int dev_from = 0, dev_new = 0;
    for (const std::string& id : owned_by(s, from)) dev_from += dev(s, id);
    for (const std::string& id : p.provinces) dev_new += dev(s, id);
    s.next_state_number = std::max<std::uint64_t>(s.next_state_number, std::stoull(tag.substr(1)) + 1);

    // 1. The nation, in the registry the game already has.
    world::Nation n;
    n.tag = tag;
    n.name = p.name;
    n.color = p.color;
    n.entity_type = p.regime_entity;
    n.region = fromn.region;
    n.capital = p.capital;
    n.capital_name = place_name(s, p.capital);
    n.status = "game";
    n.notes = "Stato nato durante la partita (" + origin_name(q.origin) + "): " + q.cause;
    n.start_date = format_iso(s.date());
    if (p.leader == 0) {
        n.government_kind = "collective";
        n.government_office = r.names.count(q.origin == "unification" ? "union" : "provisional") ? std::string("governo provvisorio") : std::string();
        n.government_note = "nessun capo: governa un consiglio formato alla fondazione";
    }
    s.campaign.nations.push_back(n);

    // 2. The provinces: owner, controller, history; the contested ones keep their owner and gain a claim.
    // ED-3.5: one territorial event for the whole founding, the old state's capital included (step 9).
    TerritorialEvent header;
    header.kind = !q.restores.empty() ? "restoration" : q.origin == "civil_war" ? "independence" : q.origin == "successor" ? "fragmentation" : q.origin;
    header.category = "political";
    header.state = from;
    header.recipient = tag;
    header.cause = q.cause;
    TerritoryScope territorial(s, header);
    for (const std::string& id : p.provinces) {
        move_province(s, id, tag, side);
        Discontent& d = s.discontent[id];
        d.value = std::max(0, d.value - r.get(r.founding, "independence_relief"));
        d.target = std::min(d.target, d.value);
        d.autonomy = 0;
        d.resentment = 0;
    }
    for (const std::string& id : p.contested)  // ED-3.5: with its provenance
        (void)add_claim(s, tag, id, "founding", "provincia contesa alla nascita di " + p.name + " (" + origin_name(q.origin) + ")");

    // 3. The treasury: a share of the old state's in proportion to the development taken (a transfer).
    CountryEconomy ce;
    if (const auto old = s.countries.find(from); old != s.countries.end()) {
        ce.currency = old->second.currency;
        ce.tax_level = old->second.tax_level;
        if (dev_from > 0 && old->second.treasury > 0) {
            const Money share = old->second.treasury / dev_from * dev_new * r.get(r.founding, "treasury_share") / 1000;
            old->second.treasury -= share;
            ce.treasury = share;
        }
        if (s.private_economy && dev_from > 0 && old->second.private_money > 0) {
            const Money priv = old->second.private_money / dev_from * dev_new;
            old->second.private_money -= priv;
            ce.private_money = priv;
        }
    }
    s.countries[tag] = ce;
    if (s.trade_policies.count(from)) s.trade_policies[tag] = TradePolicy{};

    // 4. The court: the leader rules (he leaves the old state's court and politics), or a council governs.
    Court court;
    court.law = "male_preference";
    court.reign_start = s.today;
    court.claim = "lawful";
    if (p.leader != 0) {
        Character& ch = s.characters.at(p.leader);
        ch.nation = tag;
        if (auto oc = s.courts.find(from); oc != s.courts.end() && oc->second.heir == p.leader) oc->second.heir = 0;
        if (auto pp = s.political.find(p.leader); pp != s.political.end()) {
            pp->second.polity = tag;
            pp->second.faction.clear();
            pp->second.body.clear();
            pp->second.office.clear();
        }
        if (auto op = s.polities.find(from); op != s.polities.end())
            for (Faction& f : op->second.factions)
                if (f.leader == p.leader) f.leader = 0;
        court.ruler = p.leader;
        court.title = "principe";
    } else {
        court.title = "consiglio di governo";
    }
    s.courts[tag] = court;

    // 5. Institutions (sim/politics) and identity (phase 3.1), built by the same code as the scenario's states.
    build_polities(s, *c.politics, *c.dynasty);
    if (p.leader == 0 && c.politics->regime(r.without_leader) && s.polities.at(tag).regime != r.without_leader)
        change_regime(s, *c.politics, *c.dynasty, tag, r.without_leader, "governo provvisorio della fondazione");
    if (c.statehood) build_identities(s, *c.statehood);
    StateIdentity& id = s.identities[tag];
    if (id.names.empty()) id.names.push_back({0, p.name, p.short_name, p.title, {}});
    id.short_name = p.short_name;
    id.short_derived = false;
    if (!p.title.empty()) id.title = p.title;
    id.names.back().from = s.today;
    id.names.back().cause = "fondazione: " + q.cause;
    id.names.back().short_name = id.short_name;
    id.names.back().title = id.title;
    id.dynamic = true;
    id.founded = s.today;
    id.origin = q.origin;
    id.origin_note = q.cause;
    id.origin_movement = q.movement;
    id.origin_civil_war = m ? m->civil_war : 0;
    id.predecessors = {from};
    if (!q.restores.empty()) add_sorted(id.predecessors, q.restores);
    id.continuity = q.restores.empty() ? q.continuity : "restored";
    id.continuity_of = q.restores.empty() ? q.continuity_of : q.restores;
    id.name_kind = p.name_kind;
    id.colors = p.second;
    id.ever_held = true;
    if (!q.restores.empty()) {
        const StateIdentity& old = s.identities.at(q.restores);
        id.symbol = old.symbol;
        id.emblem_kind = old.symbol.empty() ? "provisional" : "restored";
        id.emblem_note = old.symbol.empty() ? "identità provvisoria: lo Stato restaurato non aveva un simbolo" : "simbolo dello Stato restaurato, ripreso con la restaurazione";
    } else {
        id.symbol.clear();
        id.emblem_kind = "provisional";
        id.emblem_note = "identità provvisoria AETERNUM: nessun emblema storico documentato per uno Stato nato in partita (ED-3.4)";
    }
    add_sorted(s.identities[from].successors, tag);
    if (!q.restores.empty()) add_sorted(s.identities[q.restores].successors, tag);

    // 6. Armies: the movement's become the new state's; those of the old state given by the agreement too; the old
    //    state's others stay its own (sent home when it is not at war with the new one).
    std::vector<std::uint64_t> converted;
    for (auto& [aid, a] : s.armies) {
        const bool rebel = !side.empty() && a.owner == side;
        const bool given = std::find(q.armies.begin(), q.armies.end(), aid) != q.armies.end();
        if (!rebel && !given) continue;
        a.owner = tag;
        a.order = ArmyOrder{};
        a.retreating = false;
        converted.push_back(aid);
    }
    for (auto& [cid, cm] : s.commanders)
        if (cm.army != 0 && std::find(converted.begin(), converted.end(), cm.army) != converted.end()) cm.owner = tag;
    if (!side.empty()) end_battles_between(s, side, from);
    if (!q.war_with_predecessor) end_battles_between(s, tag, from);
    cancel_recruitments_outside(s, c, from);
    if (!q.war_with_predecessor && c.military && c.graph)
        for (auto& [aid, a] : s.armies)
            if (a.owner == from && a.battle == 0)
                if (const world::ProvinceState* ps = s.campaign.state(a.province); ps && ps->owner == tag) (void)order_return(s, *c.military, *c.graph, aid, false);
    if (q.militia) raise_militia(s, c, tag, p.capital, static_cast<int>(p.provinces.size()));

    // 7. The movement ends in its state; the others of the old state lose the provinces that left.
    if (m) {
        m->stage = "ended";
        m->ended = s.today;
        m->outcome = "indipendenza: nasce lo Stato " + p.name;
        m->relation = "truce";
        if (m->civil_war != 0)
            if (auto w = s.civil_wars.find(m->civil_war); w != s.civil_wars.end()) {
                bool others = false;
                for (const std::uint64_t mid : w->second.movements)
                    if (mid != m->id && s.movements.count(mid) && s.movements.at(mid).armed()) others = true;
                if (!others) {
                    w->second.status = "ended";
                    w->second.ended = s.today;
                    w->second.outcome = "indipendenza: nasce lo Stato " + p.name;
                }
            }
    }
    for (auto& [mid, other] : s.movements) {
        if (other.state != from || !other.active() || (m && mid == m->id)) continue;
        auto& v = other.provinces;
        v.erase(std::remove_if(v.begin(), v.end(), [&](const std::string& x) { return std::binary_search(p.provinces.begin(), p.provinces.end(), x); }), v.end());
    }

    // 8. Relations: a truce and a recognition when the old state agrees, a war of independence when it refuses.
    if (q.recognized_by_predecessor) {
        (void)make_truce(s, tag, from, s.today + r.get(r.founding, "truce_months") * 30, {}, "separazione accettata da " + fromn.name);  // ED-3.6
        add_sorted(id.recognized_by, from);
        note_recognition(s, from, tag, "recognized", "accetta la separazione", q.source);
    }
    if (q.war_with_predecessor) {
        if (c.military) open_war_record(s, *c.military, tag, from, "independence");
        s.campaign.relations.push_back({"war", tag, from, format_iso(s.date()), "game", "", "guerra d'indipendenza"});
        add_sorted(id.refused_by, from);
        note_recognition(s, from, tag, "refused", "guerra d'indipendenza", q.source);
    }

    // 9. The old state's capital, if it left with the provinces; a state left with nothing is noted (exile, not dissolved).
    if (std::binary_search(p.provinces.begin(), p.provinces.end(), from_capital)) relocate_capital(s, from, "la capitale passa a " + p.name);
    if (provinces_held(s, from) == 0) note_landless(s, from, "tutte le sue province passano a " + p.name, q.source);

    // 10. The history: the founding of the new state, the loss of the old one; the chronicle keeps the movement's path.
    PoliticalEvent born = state_event(s, tag, q.restores.empty() ? "state_founded" : "restoration", q.source, q.cause);
    born.predecessor = from;
    born.provinces = p.provinces;
    born.capital_before.clear();
    born.capital_after = p.capital;
    born.movement = q.movement;
    born.conflict = m ? m->civil_war : 0;
    born.name_after = p.name;
    born.outcome = q.war_with_predecessor ? "non riconosciuto da " + fromn.name + ": guerra d'indipendenza" : q.recognized_by_predecessor ? "riconosciuto da " + fromn.name : "in attesa di riconoscimento";
    born.consequences = {std::to_string(p.provinces.size()) + " province: " + join(p.provinces), "capitale " + place_name(s, p.capital),
                         p.leader != 0 ? "governa " + s.characters.at(p.leader).name : "governa un consiglio provvisorio",
                         std::to_string(converted.size()) + " eserciti passano al nuovo Stato"};
    if (!p.contested.empty()) born.consequences.push_back("province contese, restano a " + fromn.name + ": " + join(p.contested));
    if (!q.restores.empty()) born.consequences.push_back("restaura " + name_of(s, q.restores));
    record(s, std::move(born), q.restores.empty() ? "state_founded" : "state_restored",
           (q.restores.empty() ? "Nasce " : "Restaurato ") + p.name + " (" + origin_name(q.origin) + "), da " + fromn.name);
    if (!s.political_events.empty() && territorial.event().political_event == 0) territorial.event().political_event = s.political_events.back().id;
    // ED-3.6: a restored state claims what the state it restores lost (the province history says it held it), for a time.
    if (!q.restores.empty() && s.diplomacy_rules && s.diplomacy_rules->treaties.claim_restoration_years > 0) {
        std::set<std::string> lost_by_old;
        for (const auto& [pid, h] : s.province_history)
            for (const ProvinceChange& ch : h.changes)
                if (ch.kind == "owner" && ch.from == q.restores) lost_by_old.insert(pid);
        for (const std::string& pid : lost_by_old)
            if (const world::ProvinceState* ps = s.campaign.state(pid); ps && ps->owner != tag && !ps->owner.empty())
                (void)add_claim(s, tag, pid, "restoration", "terra di " + name_of(s, q.restores) + " prima della sua dissoluzione",
                                s.today + s.diplomacy_rules->treaties.claim_restoration_years * 365);
    }
    const std::string loss_kind = q.origin == "independence" || q.origin == "civil_war" ? "independence" : q.origin == "fragmentation" || q.origin == "successor" ? "successor" : "secession";
    PoliticalEvent lost = state_event(s, from, loss_kind, q.source, q.cause);
    lost.successors = {tag};
    lost.provinces = p.provinces;
    lost.capital_before = from_capital;
    if (const world::Nation* nn = s.campaign.nation(from)) lost.capital_after = nn->capital;
    lost.movement = q.movement;
    lost.consequences = {std::to_string(p.provinces.size()) + " province passano a " + p.name};
    record(s, std::move(lost), "state_secession", fromn.name + " perde " + std::to_string(p.provinces.size()) + " province: nasce " + p.name);
    s.changes.owners = true;
    s.changes.heads = true;
    if (q.fail_after_commit_for_tests) return {false, "fallimento simulato dopo il commit (test)", {}, {}};
    return {true, {}, tag, {tag}};
}

}  // namespace

ChangeResult found_state(GameState& s, const StateContext& c, const FoundingRequest& q) {
    const FoundingPlan p = plan_founding(s, c, q);
    if (!p.ok) return {false, p.reason, {}, {}};
    return transaction(s, [&] { return commit_founding(s, c, q, p); });
}

FoundingRequest request_from_movement(const GameState& s, const StateContext& c, const RebelMovement& m, const std::string& source) {
    FoundingRequest q;
    q.from = m.state;
    q.movement = m.id;
    q.origin = m.civil_war != 0 ? "civil_war" : "independence";
    q.source = source;
    q.cause = m.name + ": " + (source == "war" ? "vittoria nella guerra d'indipendenza" : source == "independence" ? "dichiarazione d'indipendenza" : "separazione concordata");
    const int support_from = c.rules ? c.rules->get(c.rules->founding, "support_from") : 0;
    // Held by its side: taken. Its own still held by the state: taken if they support it and touch the held ones.
    std::set<std::string> taken, rest;
    for (const std::string& p : m.provinces) {
        const world::ProvinceState* ps = s.campaign.state(p);
        if (!ps || ps->owner != m.state) continue;
        if (ps->controller == m.side() || (!m.armed() && ps->controller.empty())) taken.insert(p);
        else rest.insert(p);
    }
    for (const auto& [id, ps] : s.campaign.provinces)
        if (ps.owner == m.state && ps.controller == m.side()) taken.insert(id);
    bool grew = true;
    while (grew) {
        grew = false;
        for (auto it = rest.begin(); it != rest.end();) {
            bool touches = !c.graph;
            if (c.graph)
                if (const int v = c.graph->index(*it); v >= 0)
                    for (const int w : c.graph->neighbours(v)) touches = touches || taken.count(c.graph->id(w)) > 0;
            const world::ProvinceState* ps = s.campaign.state(*it);
            if (touches && discontent_of(s, *it) >= support_from && ps && (ps->controller.empty() || ps->controller == m.side())) {
                taken.insert(*it);
                it = rest.erase(it);
                grew = true;
            } else {
                ++it;
            }
        }
    }
    q.provinces.assign(taken.begin(), taken.end());
    q.contested.assign(rest.begin(), rest.end());
    // A restoration when most of its land was one dissolved state's.
    if (c.rules && !q.provinces.empty()) {
        std::map<std::string, int> former;
        for (const std::string& p : q.provinces)
            if (const auto h = s.province_history.find(p); h != s.province_history.end()) {
                std::set<std::string> seen;
                for (const ProvinceChange& ch : h->second.changes)
                    if (ch.kind == "owner" && is_dissolved(s, ch.from) && seen.insert(ch.from).second) ++former[ch.from];
            }
        for (const auto& [tag, count] : former)
            if (count * 1000 >= c.rules->get(c.rules->restoration, "former_share") * static_cast<int>(q.provinces.size())) {
                q.restores = tag;
                q.origin = "restoration";
                break;
            }
    }
    return q;
}

ChangeResult found_from_movement(GameState& s, const StateContext& c, std::uint64_t movement) {
    const auto it = s.movements.find(movement);
    if (it == s.movements.end()) return {false, "movimento inesistente", {}, {}};
    const RebelMovement& m = it->second;
    if (!c.rules) return {false, "regole degli Stati non caricate", {}, {}};
    if (m.kind != "independence") return {false, "solo un movimento indipendentista fonda uno Stato: gli altri cambiano il governo dello Stato", {}, {}};
    if (std::find(m.goals.begin(), m.goals.end(), "independence") == m.goals.end()) return {false, "il movimento non chiede l'indipendenza", {}, {}};
    if (m.organization < c.rules->get(c.rules->founding, "min_organization")) return {false, "organizzazione insufficiente per governare uno Stato", {}, {}};
    FoundingRequest q = request_from_movement(s, c, m, "war");
    int held = 0;
    for (const std::string& p : m.provinces)
        if (const world::ProvinceState* ps = s.campaign.state(p); ps && ps->owner == m.state && ps->controller == m.side()) ++held;
    for (const auto& [id, ps] : s.campaign.provinces)
        if (ps.owner == m.state && ps.controller == m.side() && std::find(m.provinces.begin(), m.provinces.end(), id) == m.provinces.end()) ++held;
    const int need = c.rules->get(c.rules->founding, "control_share");
    if (m.provinces.empty() || held * 1000 < need * static_cast<int>(m.provinces.size())) return {false, "controllo insufficiente: il movimento tiene " + std::to_string(held) + " province su " + std::to_string(m.provinces.size()), {}, {}};
    q.recognized_by_predecessor = true;  // the war it lost imposes the separation
    return found_state(s, c, q);
}

std::vector<const RebelMovement*> autonomous_regions(const GameState& s) {
    std::vector<const RebelMovement*> out;
    for (const auto& [id, m] : s.movements) {
        if (m.kind != "independence" || m.armed() || std::find(m.goals.begin(), m.goals.end(), "independence") == m.goals.end()) continue;
        bool founder = false;
        for (const auto& [tag, sid] : s.identities) founder = founder || sid.origin_movement == id;
        if (founder) continue;
        bool autonomous = false;
        for (const std::string& p : m.provinces) {
            const world::ProvinceState* ps = s.campaign.state(p);
            const auto d = s.discontent.find(p);
            autonomous = autonomous || (ps && ps->owner == m.state && d != s.discontent.end() && d->second.autonomy != 0);
        }
        if (autonomous) out.push_back(&m);
    }
    return out;
}

ActionResult can_declare_independence(const GameState& s, const StateContext& c, std::uint64_t movement) {
    if (!c.rules) return {false, "regole degli Stati non caricate"};
    const auto it = s.movements.find(movement);
    if (it == s.movements.end()) return {false, "movimento inesistente"};
    const RebelMovement& m = it->second;
    const auto cands = autonomous_regions(s);
    if (std::find(cands.begin(), cands.end(), &m) == cands.end()) return {false, "solo una regione che ha ottenuto l'autonomia può dichiararsi indipendente"};
    if (is_dissolved(s, m.state)) return {false, "lo Stato non esiste più"};
    std::vector<std::string> autonomous;
    int since = std::numeric_limits<int>::min(), sum = 0;  // serial days of 1444 are negative: never start from 0
    for (const std::string& p : m.provinces) {
        const world::ProvinceState* ps = s.campaign.state(p);
        const auto d = s.discontent.find(p);
        if (!ps || ps->owner != m.state || d == s.discontent.end() || d->second.autonomy == 0) continue;
        autonomous.push_back(p);
        since = std::max(since, d->second.autonomy);
        sum += d->second.value;
    }
    const StateRules& r = *c.rules;
    if (static_cast<int>(autonomous.size()) < r.get(r.founding, "min_provinces")) return {false, "province autonome insufficienti"};
    if ((s.today - since) < r.get(r.founding, "autonomy_months") * 30) return {false, "autonomia troppo recente"};
    if (sum / static_cast<int>(autonomous.size()) < r.get(r.founding, "declaration_discontent")) return {false, "sostegno insufficiente: le province autonome sono soddisfatte"};
    return {true, {}};
}

namespace {

// The predecessor's answer to a declaration (its AI; the player's state refuses unless it granted the independence).
bool predecessor_accepts(const GameState& s, const StateRules& r, const std::string& tag) {
    if (tag == s.player) return false;
    const auto p = s.polities.find(tag);
    if (p != s.polities.end() && p->second.legitimacy < r.get(r.predecessor_ai, "accept_legitimacy_below")) return true;
    if (const auto ce = s.countries.find(tag); ce != s.countries.end() && ce->second.stability < r.get(r.predecessor_ai, "accept_stability_below")) return true;
    for (const world::Relation& x : s.campaign.relations)
        if (x.type == "war" && (x.a == tag || x.b == tag)) return true;
    return false;
}

FoundingRequest region_request(const GameState& s, const StateContext& c, const RebelMovement& m) {
    FoundingRequest q = request_from_movement(s, c, m, "independence");
    q.origin = q.restores.empty() ? "secession" : "restoration";
    // Only its autonomous provinces go; the others it named are contested.
    std::vector<std::string> keep, contested = q.contested;
    for (const std::string& p : q.provinces) {
        const auto d = s.discontent.find(p);
        if (d != s.discontent.end() && d->second.autonomy != 0) keep.push_back(p);
        else contested.push_back(p);
    }
    q.provinces = keep;
    std::sort(contested.begin(), contested.end());
    contested.erase(std::unique(contested.begin(), contested.end()), contested.end());
    q.contested = contested;
    return q;
}

}  // namespace

ChangeResult declare_independence(GameState& s, const StateContext& c, std::uint64_t movement) {
    if (auto can = can_declare_independence(s, c, movement); !can.ok) return {false, can.reason, {}, {}};
    const RebelMovement& m = s.movements.at(movement);
    FoundingRequest q = region_request(s, c, m);
    if (predecessor_accepts(s, *c.rules, m.state)) {
        q.source = "agreement";
        q.recognized_by_predecessor = true;
        q.cause = m.name + ": indipendenza dichiarata e accettata da " + name_of(s, m.state);
    } else {
        q.war_with_predecessor = true;
        q.militia = true;
        q.cause = m.name + ": indipendenza dichiarata, respinta da " + name_of(s, m.state);
    }
    ChangeResult r = found_state(s, c, q);
    if (r.ok && q.war_with_predecessor) {
        PoliticalEvent e = state_event(s, r.tag, "independence_war", "war", q.cause);
        e.predecessor = m.state;
        e.consequences = {"guerra tra " + name_of(s, r.tag) + " e " + name_of(s, m.state)};
        record(s, std::move(e), "war_declared", name_of(s, m.state) + " non accetta l'indipendenza: guerra con " + name_of(s, r.tag));
    }
    return r;
}

ChangeResult grant_independence(GameState& s, const StateContext& c, const std::string& tag, std::uint64_t movement) {
    const auto it = s.movements.find(movement);
    if (it == s.movements.end() || it->second.state != tag) return {false, "movimento non di questo Stato", {}, {}};
    const auto cands = autonomous_regions(s);
    if (std::find(cands.begin(), cands.end(), &it->second) == cands.end()) return {false, "solo una regione autonoma che chiede l'indipendenza può riceverla", {}, {}};
    FoundingRequest q = region_request(s, c, it->second);
    q.source = "agreement";
    q.recognized_by_predecessor = true;
    q.cause = it->second.name + ": indipendenza concessa dal governo di " + name_of(s, tag);
    return found_state(s, c, q);
}

// --- dissolution ---------------------------------------------------------------------------------------------------

ActionResult can_dissolve(const GameState& s, const std::string& tag) {
    if (!s.campaign.nation(tag)) return {false, "Stato sconosciuto"};
    if (is_dissolved(s, tag)) return {false, "già dissolto"};
    if (provinces_held(s, tag) > 0) return {false, name_of(s, tag) + " ha ancora province: va prima diviso"};
    return {true, {}};
}

ChangeResult dissolve_state(GameState& s, const std::string& tag, const DissolutionSpec& d) {
    if (auto can = can_dissolve(s, tag); !can.ok) return {false, can.reason, {}, {}};
    for (const std::string& t : d.successors)
        if (!s.campaign.nation(t) || is_dissolved(s, t)) return {false, "successore non valido: " + t, {}, {}};
    if (!d.continuity_to.empty() && std::find(d.successors.begin(), d.successors.end(), d.continuity_to) == d.successors.end())
        return {false, "la continuità va a uno dei successori", {}, {}};
    return transaction(s, [&]() -> ChangeResult {
        // Wars end (a white peace with each enemy), with their records; nothing points to it any more.
        std::vector<std::string> enemies;
        for (const world::Relation& x : s.campaign.relations)
            if (x.type == "war" && (x.a == tag || x.b == tag)) enemies.push_back(x.a == tag ? x.b : x.a);
        for (const std::string& e : enemies) (void)make_peace(s, tag, e, false);
        s.war_records.erase(std::remove_if(s.war_records.begin(), s.war_records.end(), [&](const WarRecord& w) { return w.a == tag || w.b == tag; }), s.war_records.end());
        s.peace_offers.erase(std::remove_if(s.peace_offers.begin(), s.peace_offers.end(), [&](const PeaceOffer& o) { return o.from == tag || o.to == tag; }), s.peace_offers.end());
        // Bonds: its vassals are free, its own bond ends; alliances, treaties, truces, proposals, embargoes go.
        // ED-3.6: its treaties end annulled and go to the archive; a successor inherits none of them.
        close_diplomacy_of(s, tag, "Stato dissolto");
        auto& rel = s.campaign.relations;
        rel.erase(std::remove_if(rel.begin(), rel.end(), [&](const world::Relation& x) { return x.a == tag || x.b == tag; }), rel.end());
        s.crown_unions.erase(std::remove_if(s.crown_unions.begin(), s.crown_unions.end(), [&](const CrownUnion& u) { return u.junior == tag || u.senior == tag; }), s.crown_unions.end());
        s.contests.erase(tag);
        s.reparations.erase(std::remove_if(s.reparations.begin(), s.reparations.end(), [&](const Reparation& x) { return x.payer == tag || x.payee == tag; }), s.reparations.end());
        // Armies and their commanders: to the successor that continues it, otherwise disbanded; recruitments end.
        std::vector<std::uint64_t> armies;
        for (const auto& [id, a] : s.armies)
            if (a.owner == tag) armies.push_back(id);
        for (const std::uint64_t id : armies) {
            if (!d.continuity_to.empty()) {
                s.armies.at(id).owner = d.continuity_to;
                s.armies.at(id).order = ArmyOrder{};
            } else {
                (void)disband(s, id, false);
                s.armies.erase(id);
            }
        }
        for (auto it = s.commanders.begin(); it != s.commanders.end();) {
            if (it->second.owner != tag) {
                ++it;
                continue;
            }
            if (!d.continuity_to.empty()) {
                it->second.owner = d.continuity_to;
                ++it;
            } else {
                it = s.commanders.erase(it);
            }
        }
        for (auto it = s.recruitments.begin(); it != s.recruitments.end();) it = it->second.owner == tag ? s.recruitments.erase(it) : std::next(it);
        // Its money: to the successor that continues it; otherwise it is gone with the state.
        if (auto ce = s.countries.find(tag); ce != s.countries.end()) {
            if (!d.continuity_to.empty() && ce->second.treasury > 0)
                if (auto to = s.countries.find(d.continuity_to); to != s.countries.end()) to->second.treasury += treasury_for(s, tag, d.continuity_to, ce->second.treasury);  // ED-3.9: converted through the money of account
            ce->second.treasury = 0;
            ce->second.loans.clear();
        }
        // Claims of provinces on it end; movements born in it end.
        (void)void_claims_of(s, tag, "lo Stato rivendicante è dissolto");  // ED-3.5: recorded, not just erased
        for (auto& [mid, m] : s.movements)
            if (m.state == tag && m.active()) {
                m.stage = "ended";
                m.ended = s.today;
                m.outcome = "lo Stato si è dissolto";
            }
        // The identity stays, closed; its capital is none; the successors know where they come from.
        StateIdentity& id = s.identities[tag];
        id.dissolved = s.today;
        id.dissolution_cause = d.cause;
        id.absorbed_by = d.absorbed_by;
        for (const std::string& t : d.successors) {
            add_sorted(id.successors, t);
            StateIdentity& sid = s.identities[t];
            add_sorted(sid.predecessors, tag);
            if (t == d.continuity_to) {
                sid.continuity = sid.dynamic ? "continuing" : sid.continuity;
                sid.continuity_of = tag;
            }
        }
        std::string capital_before;
        if (world::Nation* n = nation_mut(s, tag)) {
            capital_before = n->capital;
            n->capital.clear();
            n->capital_name.clear();
            n->capital_note = "Stato dissolto il " + format_it(s.date());
        }
        PoliticalEvent e = state_event(s, tag, d.absorbed_by.empty() ? "state_dissolved" : "absorbed", d.source, d.cause);
        e.successors = d.successors;
        e.predecessor = d.absorbed_by;
        e.capital_before = capital_before;
        e.capital_after.clear();
        e.outcome = d.continuity_to.empty() ? "nessuno ne conserva la continuità" : "continuità a " + name_of(s, d.continuity_to);
        e.consequences = {"lo Stato cessa di esistere; identità e storia restano nell'archivio", "eserciti: " + std::string(d.continuity_to.empty() ? "sciolti" : "passano a " + name_of(s, d.continuity_to))};
        record(s, std::move(e), "state_dissolved", name_of(s, tag) + " cessa di esistere: " + d.cause);
        s.changes.owners = true;
        return {true, {}, tag, {}};
    });
}

ChangeResult fragment_state(GameState& s, const StateContext& c, const std::string& tag, const std::vector<std::vector<std::string>>& groups, int continuing,
                            const std::string& cause) {
    if (!rules_ready(c)) return {false, "regole non caricate", {}, {}};
    if (is_dissolved(s, tag) || !s.campaign.nation(tag)) return {false, "Stato inesistente o dissolto", {}, {}};
    if (groups.empty()) return {false, "nessun gruppo di province", {}, {}};
    std::set<std::string> seen;
    for (const auto& g : groups)
        for (const std::string& p : g) {
            if (!seen.insert(p).second) return {false, place_name(s, p) + " è in due gruppi", {}, {}};
            const world::ProvinceState* ps = s.campaign.state(p);
            if (!ps || ps->owner != tag) return {false, place_name(s, p) + " non è di " + name_of(s, tag), {}, {}};
        }
    if (continuing >= static_cast<int>(groups.size())) return {false, "gruppo continuatore inesistente", {}, {}};
    const bool all = seen.size() == owned_by(s, tag).size();
    if (continuing < 0 && !all) return {false, "senza uno Stato che continua, ogni provincia va a un successore", {}, {}};
    return transaction(s, [&]() -> ChangeResult {
        ChangeResult out{true, {}, {}, {}};
        for (std::size_t i = 0; i < groups.size(); ++i) {
            if (static_cast<int>(i) == continuing) continue;
            FoundingRequest q;
            q.from = tag;
            q.provinces = groups[i];
            q.origin = "fragmentation";
            q.source = continuing < 0 ? "dissolution" : "collapse";
            q.cause = cause;
            q.continuity = "new";
            q.recognized_by_predecessor = continuing >= 0;
            const FoundingPlan p = plan_founding(s, c, q);
            if (!p.ok) return {false, "successore " + std::to_string(i + 1) + ": " + p.reason, {}, {}};
            ChangeResult r = commit_founding(s, c, q, p);
            if (!r.ok) return r;
            out.tags.push_back(r.tag);
        }
        if (continuing < 0) {
            DissolutionSpec d;
            d.cause = cause;
            d.source = "dissolution";
            d.successors = out.tags;
            ChangeResult r = dissolve_state(s, tag, d);
            if (!r.ok) return r;
        } else {
            for (const std::string& t : out.tags) s.identities[t].continuity = "new";
        }
        out.tag = out.tags.empty() ? std::string() : out.tags.front();
        return out;
    });
}

// --- unification -----------------------------------------------------------------------------------------------------

ActionResult can_unify(const GameState& s, const StateContext& c, const std::string& a, const std::string& b, const std::string& mode) {
    if (!rules_ready(c)) return {false, "regole non caricate"};
    if (a == b || !s.campaign.nation(a) || !s.campaign.nation(b)) return {false, "servono due Stati"};
    if (is_dissolved(s, a) || is_dissolved(s, b)) return {false, "uno dei due è dissolto"};
    if (provinces_held(s, a) == 0 || provinces_held(s, b) == 0) return {false, "entrambi devono avere territorio"};
    if (mode != "merge" && mode != "new") return {false, "modo di unificazione sconosciuto: " + mode};
    if (at_war(s, a, b)) return {false, "i due Stati sono in guerra"};
    if (mode == "new" && (a == s.player || b == s.player)) return {false, "lo Stato del giocatore non confluisce in un nuovo Stato"};
    if (mode == "merge" && b == s.player) return {false, "lo Stato del giocatore non viene assorbito"};
    bool tie = false;
    for (const CrownUnion& u : s.crown_unions) tie = tie || (u.junior == a && u.senior == b) || (u.junior == b && u.senior == a);
    for (const world::Relation& x : s.campaign.relations)
        tie = tie || ((x.type == "vassal" || x.type == "personal_union") && ((x.a == a && x.b == b) || (x.a == b && x.b == a)));
    if (!tie && c.diplomacy) tie = opinion(s, *c.diplomacy, c.graph, a, b).total >= 100 && opinion(s, *c.diplomacy, c.graph, b, a).total >= 100;
    if (!tie) return {false, "nessun legame tra i due: né unione delle corone, né vassallaggio, né un'intesa piena"};
    return {true, {}};
}

ChangeResult unify_states(GameState& s, const StateContext& c, const std::string& a, const std::string& b, const std::string& mode, const std::string& cause) {
    if (auto can = can_unify(s, c, a, b, mode); !can.ok) return {false, can.reason, {}, {}};
    return transaction(s, [&]() -> ChangeResult {
        std::string into = a;
        if (mode == "new") {
            // The new state is founded on a's land (keeping a's capital), then b's land joins it; both end.
            FoundingRequest q;
            q.from = a;
            q.provinces = owned_by(s, a);
            q.origin = "unification";
            q.source = "fusion";
            q.cause = cause;
            if (const world::Nation* na = s.campaign.nation(a); na && !na->capital.empty() && s.campaign.state(na->capital) && s.campaign.state(na->capital)->owner == a) q.capital = na->capital;
            q.recognized_by_predecessor = true;
            q.armies.clear();
            for (const auto& [id, army] : s.armies)
                if (army.owner == a) q.armies.push_back(id);
            const FoundingPlan p = plan_founding(s, c, q);
            if (!p.ok) return {false, p.reason, {}, {}};
            ChangeResult r = commit_founding(s, c, q, p);
            if (!r.ok) return r;
            into = r.tag;
        }
        // b's provinces, armies and money pass to `into`.
        {
            TerritorialEvent header;  // ED-3.5
            header.kind = "unification";
            header.category = "political";
            header.state = b;
            header.recipient = into;
            header.cause = cause;
            TerritoryScope territorial(s, header);
            for (const std::string& id : owned_by(s, b)) move_province(s, id, into, {});
        }
        for (auto& [id, army] : s.armies)
            if (army.owner == b) {
                army.owner = into;
                army.order = ArmyOrder{};
            }
        for (auto& [id, k] : s.commanders)
            if (k.owner == b) k.owner = into;
        for (auto it = s.recruitments.begin(); it != s.recruitments.end();) it = it->second.owner == b ? s.recruitments.erase(it) : std::next(it);
        if (auto cb = s.countries.find(b); cb != s.countries.end() && cb->second.treasury > 0)
            if (auto ci = s.countries.find(into); ci != s.countries.end()) {
                ci->second.treasury += treasury_for(s, b, into, cb->second.treasury);  // ED-3.9: converted into the union's currency
                cb->second.treasury = 0;
            }
        // Wars of b with third states end (the union does not inherit them); relations between the two go.
        DissolutionSpec db;
        db.cause = cause;
        db.source = "fusion";
        db.successors = {into};
        db.absorbed_by = into;
        if (mode == "merge") db.continuity_to.clear();
        ChangeResult rb = dissolve_state(s, b, db);
        if (!rb.ok) return rb;
        if (mode == "new") {
            DissolutionSpec da;
            da.cause = cause;
            da.source = "fusion";
            da.successors = {into};
            da.absorbed_by = into;
            ChangeResult ra = dissolve_state(s, a, da);
            if (!ra.ok) return ra;
            StateIdentity& nid = s.identities[into];
            nid.predecessors = {a, b};
            std::sort(nid.predecessors.begin(), nid.predecessors.end());
            nid.continuity = "new";
            nid.recognized_by.clear();  // a new state: the world judges it again
        } else {
            add_sorted(s.identities[a].predecessors, b);
        }
        PoliticalEvent e = state_event(s, into, "unification", "fusion", cause);
        e.predecessor = mode == "new" ? a : b;
        e.successors = {into};
        e.provinces = owned_by(s, into);
        e.outcome = mode == "new" ? "nasce " + name_of(s, into) + " dall'unione di " + name_of(s, a) + " e " + name_of(s, b) : name_of(s, b) + " confluisce in " + name_of(s, a);
        e.consequences = {"province, eserciti e tesoro uniti", "capitale " + place_name(s, s.campaign.nation(into)->capital)};
        const std::string text = e.outcome;
        record(s, std::move(e), "states_unified", text);
        relocate_capital(s, into, "unificazione");
        return {true, {}, into, {into}};
    });
}

// --- restoration -----------------------------------------------------------------------------------------------------

ActionResult can_restore(const GameState& s, const StateContext& c, const std::string& old, const std::vector<std::string>& provinces) {
    if (!c.rules) return {false, "regole non caricate"};
    const auto id = s.identities.find(old);
    if (id == s.identities.end() || id->second.dissolved == 0) return {false, "si restaura solo uno Stato dissolto"};
    if (provinces.empty()) return {false, "nessuna provincia"};
    const auto former = former_territory(s, old);
    int count = 0;
    for (const std::string& p : provinces) count += std::find(former.begin(), former.end(), p) != former.end() ? 1 : 0;
    if (count * 1000 < c.rules->get(c.rules->restoration, "former_share") * static_cast<int>(provinces.size()))
        return {false, "le province non sono state, per la maggior parte, di " + name_of(s, old)};
    return {true, {}};
}

ChangeResult restore_state(GameState& s, const StateContext& c, const std::string& old, const std::string& from, const std::vector<std::string>& provinces,
                           const std::string& cause, const std::string& source) {
    if (auto can = can_restore(s, c, old, provinces); !can.ok) return {false, can.reason, {}, {}};
    FoundingRequest q;
    q.from = from;
    q.provinces = provinces;
    q.origin = "restoration";
    q.source = source;
    q.restores = old;
    q.cause = cause;
    q.recognized_by_predecessor = source == "treaty" || source == "agreement";
    return found_state(s, c, q);
}

void absorb_state(GameState& s, const std::string& tag, const std::string& into, const std::string& cause) {
    if (provinces_held(s, tag) > 0 || is_dissolved(s, tag)) return;
    DissolutionSpec d;
    d.cause = cause;
    d.source = "fusion";
    d.successors = {into};
    d.absorbed_by = into;
    (void)dissolve_state(s, tag, d);
}

// --- the month ---------------------------------------------------------------------------------------------------

void states_month(GameState& s, const StateContext& c) {
    if (!c.rules) return;
    const StateRules& r = *c.rules;
    std::map<std::string, int> held;
    for (const auto& [id, p] : s.campaign.provinces)
        if (!p.owner.empty()) ++held[p.owner];
    // 1. Land lost or regained.
    for (const world::Nation& n : s.campaign.nations) {
        if (is_dissolved(s, n.tag)) continue;
        const int h = held.count(n.tag) ? held.at(n.tag) : 0;
        StateIdentity* id = nullptr;
        if (const auto it = s.identities.find(n.tag); it != s.identities.end()) id = &it->second;
        if (h > 0) {
            if (!id) continue;  // a state with no identity yet (statehood off): nothing to keep
            id->ever_held = true;
            if (id->landless_since != 0) {
                id->landless_since = 0;
                PoliticalEvent e = state_event(s, n.tag, "territory_regained", "war", "riconquista del territorio");
                record(s, std::move(e), "state_returns", n.name + " torna ad avere territorio");
            }
        } else if (id && id->ever_held && id->landless_since == 0) {
            // Annexed? Its provinces went to one state this month.
            std::set<std::string> to;
            for (const auto& [pid, t] : s.province_history)
                for (const ProvinceChange& ch : t.changes)
                    if (ch.kind == "owner" && ch.from == n.tag && s.today - ch.day <= 31) to.insert(ch.to);
            const bool annexed = to.size() == 1;
            note_landless(s, n.tag, annexed ? "annesso da " + name_of(s, *to.begin()) : "ha perso tutte le province", annexed ? "treaty" : "war");
            if (annexed) {
                PoliticalEvent e = state_event(s, n.tag, "annexation", "treaty", "annessione");
                e.predecessor = *to.begin();
                e.consequences = {"il territorio passa a " + name_of(s, *to.begin()) + "; lo Stato non è unito ad esso e non è dissolto"};
                record(s, std::move(e), "state_annexed", n.name + " è annesso da " + name_of(s, *to.begin()));
            }
        }
    }
    // 2. Capitals no longer owned.
    std::vector<std::string> tags;
    tags.reserve(s.campaign.nations.size());
    for (const world::Nation& n : s.campaign.nations) tags.push_back(n.tag);
    for (const std::string& tag : tags) {
        const world::Nation* n = s.campaign.nation(tag);
        if (!n || is_dissolved(s, tag) || !held.count(tag) || n->capital.empty()) continue;
        const auto id = s.identities.find(tag);
        if (id == s.identities.end() || !(id->second.dynamic || id->second.ever_held)) continue;
        const world::ProvinceState* p = s.campaign.state(n->capital);
        if (!p || p->owner == tag) continue;
        // A capital of the scenario outside the state (the data of 1444 have some) is left as it is: only a capital lost in play moves.
        bool lost = id->second.dynamic;
        if (const auto h = s.province_history.find(n->capital); !lost && h != s.province_history.end())
            for (const ProvinceChange& ch : h->second.changes) lost = lost || (ch.kind == "owner" && ch.from == tag);
        if (lost) relocate_capital(s, tag, place_name(s, n->capital) + " non è più dello Stato");
    }
    // 3. Dissolution by the rules: long without land, or without land and without anyone to lead it.
    std::vector<std::string> landless;
    for (const auto& [tag, id] : s.identities)
        if (id.dissolved == 0 && id.landless_since != 0 && tag != s.player) landless.push_back(tag);
    for (const std::string& tag : landless) {
        const int months = (s.today - s.identities.at(tag).landless_since) / 30;
        bool war = false;
        for (const world::Relation& x : s.campaign.relations) war = war || (x.type == "war" && (x.a == tag || x.b == tag));
        const bool ruler = alive_character(s, ruler_of_court(s, tag));
        std::string cause;
        if (!ruler && months >= r.get(r.dissolution, "landless_without_ruler_months")) cause = "senza territorio e senza nessuno che lo guidi da " + std::to_string(months) + " mesi";
        else if (!war && months >= r.get(r.dissolution, "landless_months")) cause = "senza territorio da " + std::to_string(months) + " mesi e senza guerre per riaverlo";
        if (cause.empty()) continue;
        DissolutionSpec d;
        d.cause = cause;
        d.source = "dissolution";
        std::set<std::string> takers;
        for (const auto& [pid, t] : s.province_history)
            for (const ProvinceChange& ch : t.changes)
                if (ch.kind == "owner" && ch.from == tag && s.campaign.nation(ch.to) && !is_dissolved(s, ch.to)) takers.insert(ch.to);
        d.successors.assign(takers.begin(), takers.end());
        (void)dissolve_state(s, tag, d);
    }
    // 4. Declarations of independence of autonomous regions.
    std::vector<std::uint64_t> ready;
    for (const RebelMovement* m : autonomous_regions(s))
        if (can_declare_independence(s, c, m->id).ok) ready.push_back(m->id);
    for (const std::uint64_t id : ready) (void)declare_independence(s, c, id);
    // 5. Collapse: a state torn by several independence movements in arms breaks up.
    std::map<std::string, std::vector<std::uint64_t>> armed;
    for (const auto& [id, m] : s.movements)
        if (m.kind == "independence" && m.armed()) armed[m.state].push_back(id);
    for (const auto& [tag, ids] : armed) {
        if (static_cast<int>(ids.size()) < r.get(r.collapse, "min_movements")) continue;
        const auto p = s.polities.find(tag);
        if (p == s.polities.end() || p->second.legitimacy >= r.get(r.collapse, "legitimacy_below") || tag == s.player) continue;
        for (const std::uint64_t mid : ids) {
            if (!s.movements.count(mid) || !s.movements.at(mid).armed()) continue;
            FoundingRequest q = request_from_movement(s, c, s.movements.at(mid), "collapse");
            q.origin = "fragmentation";
            q.recognized_by_predecessor = true;
            q.cause = s.movements.at(mid).name + ": crollo di " + name_of(s, tag);
            (void)found_state(s, c, q);
        }
    }
    // 6. Recognition: every state with land judges the new states it has not judged (or refused long enough ago).
    // Only states in contact judge: the old state, its allies, the states on its borders (with the graph).
    const int wait = r.get(r.recognition, "wait_months") * 30;
    for (const std::string& tag : dynamic_states(s)) {
        const StateIdentity& nid = s.identities.at(tag);
        if (nid.dissolved != 0 || s.today - nid.founded < wait || !held.count(tag)) continue;
        const std::string from = nid.predecessors.empty() ? std::string() : nid.predecessors.front();
        std::set<std::string> judges;
        if (!from.empty()) {
            judges.insert(from);
            for (const std::string& a : allies_of(s, from)) judges.insert(a);
        }
        if (c.graph)
            for (const std::string& t : neighbours_of(s, *c.graph, tag)) judges.insert(t);
        for (const std::string& by : judges) {
            if (by == tag || !held.count(by) || is_dissolved(s, by)) continue;
            const StateIdentity& now = s.identities.at(tag);
            if (std::binary_search(now.recognized_by.begin(), now.recognized_by.end(), by)) continue;
            if (by == s.player) {  // ED-3.6: the player decides, through a proposal (once, then the cooldown)
                if (c.diplomacy && !std::binary_search(now.refused_by.begin(), now.refused_by.end(), by))
                    (void)request_recognition(s, *c.diplomacy, c.graph, tag, by, true);
                continue;
            }
            const bool refused = std::binary_search(now.refused_by.begin(), now.refused_by.end(), by);
            if (refused && (s.months_run % static_cast<std::uint64_t>(std::max(1, r.get(r.recognition, "reconsider_months")))) != 0) continue;
            bool yes = false;
            std::string why;
            if (by == from) {
                yes = !at_war(s, by, tag) && truce_between(s, by, tag) != nullptr;
                why = yes ? "la pace riconosce la separazione" : "non accetta la perdita delle sue province";
            } else if (!from.empty() && allied(s, by, from) && !recognizes(s, from, tag)) {
                why = "alleato di " + name_of(s, from) + ", che non lo riconosce";
            } else if (at_war(s, by, tag)) {
                why = "in guerra con esso";
            } else {
                const int o = c.diplomacy ? opinion(s, *c.diplomacy, c.graph, by, tag).total : 0;
                yes = o >= r.get(r.recognition, "opinion_from");
                why = yes ? "lo considera uno Stato di fatto" : "non ne ha una buona opinione";
            }
            if (yes || !refused) set_recognition(s, by, tag, yes, why);
        }
    }
}

void install_states(Simulation& simulation, const StateRules& rules, std::shared_ptr<const StatehoodRules> statehood, const PoliticsRules* politics,
                    std::shared_ptr<const DynastyRules> dynasty, const EconomyRules* economy, const MilitaryRules* military,
                    std::shared_ptr<const MovementGraph> graph, const RebellionRules* rebellion, const DiplomacyRules* diplomacy) {
    struct Held {
        StateRules rules;
        std::shared_ptr<const StatehoodRules> statehood;
        std::optional<PoliticsRules> politics;
        std::shared_ptr<const DynastyRules> dynasty;
        std::optional<EconomyRules> economy;
        std::optional<MilitaryRules> military;
        std::shared_ptr<const MovementGraph> graph;
        std::optional<RebellionRules> rebellion;
        std::optional<DiplomacyRules> diplomacy;
        [[nodiscard]] StateContext context() const {
            return {&rules, statehood.get(), politics ? &*politics : nullptr, dynasty.get(), economy ? &*economy : nullptr, military ? &*military : nullptr,
                    graph.get(), rebellion ? &*rebellion : nullptr, diplomacy ? &*diplomacy : nullptr};
        }
    };
    auto held = std::make_shared<Held>();
    held->rules = rules;
    held->statehood = std::move(statehood);
    if (politics) held->politics = *politics;
    held->dynasty = std::move(dynasty);
    if (economy) held->economy = *economy;
    if (military) held->military = *military;
    held->graph = std::move(graph);
    if (rebellion) held->rebellion = *rebellion;
    if (diplomacy) held->diplomacy = *diplomacy;
    simulation.add_system("states", Phase::Monthly, [held](GameState& s, Rng&) {
        if (s.months_run % static_cast<std::uint64_t>(held->rules.update_months) != 0) return;
        states_month(s, held->context());
    });
}

}  // namespace aeternum::sim

#include "sim/territory.hpp"

#include "sim/chronicle.hpp"

#include <algorithm>
#include <optional>
#include <set>
#include <unordered_map>

#include "sim/military.hpp"
#include "sim/rebels.hpp"
#include "sim/state_formation.hpp"
#include "world/world_map.hpp"

namespace aeternum::sim {
namespace {

std::string name_of(const GameState& s, const std::string& tag) {
    if (const RebelMovement* m = movement_of_side(s, tag)) return m->name.empty() ? "ribelli" : m->name;
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

bool contains(const std::vector<std::string>& v, const std::string& x) { return std::find(v.begin(), v.end(), x) != v.end(); }

TerritorialEvent& push_event(GameState& s, TerritorialEvent e) {
    TerritoryState& t = s.territory;
    e.id = t.next_event_id++;
    if (e.source.empty()) e.source = "simulation";
    t.events.push_back(std::move(e));
    if (t.events.size() > kTerritoryEventsMax && t.open != 0) {  // never the event being built
        t.events.erase(t.events.begin());
        if (t.open > 0) --t.open;
    }
    return t.events.back();
}

// The province's entry in the event, with the change applied. A new entry takes the side that changes from the change
// itself (callers record before or after writing the province) and the other side from the province as it stands.
void apply_change(TerritorialEvent& e, const GameState& s, const std::string& province, const ProvinceChange& change) {
    const bool owner = change.kind == "owner";
    for (auto it = e.changes.rbegin(); it != e.changes.rend(); ++it)
        if (it->province == province) {
            (owner ? it->owner_after : it->controller_after) = change.to;
            return;
        }
    const world::ProvinceState* p = s.campaign.state(province);
    TerritorialChange c;
    c.province = province;
    if (owner) {
        c.owner_before = change.from;
        c.owner_after = change.to;
        c.controller_before = c.controller_after = p ? p->controller : std::string();
    } else {
        c.owner_before = c.owner_after = p ? p->owner : std::string();
        c.controller_before = change.from;
        c.controller_after = change.to;
    }
    e.changes.push_back(std::move(c));
}

}  // namespace

// --- the chronology ---------------------------------------------------------------------------------------------------

TerritoryScope::TerritoryScope(GameState& state, TerritorialEvent header) : s_(state) {
    if (s_.territory.open >= 0 && static_cast<std::size_t>(s_.territory.open) < s_.territory.events.size()) return;  // joins the outer one
    header.day = s_.today;
    push_event(s_, std::move(header));
    s_.territory.open = static_cast<int>(s_.territory.events.size()) - 1;
    owner_ = true;
}

TerritoryScope::~TerritoryScope() {
    if (!owner_) return;
    TerritoryState& t = s_.territory;
    const int at = t.open;
    t.open = -1;
    if (at < 0 || static_cast<std::size_t>(at) >= t.events.size()) return;
    TerritorialEvent& e = t.events[static_cast<std::size_t>(at)];
    // Changes that came back to where they started are no change.
    e.changes.erase(std::remove_if(e.changes.begin(), e.changes.end(),
                                   [](const TerritorialChange& c) { return c.owner_before == c.owner_after && c.controller_before == c.controller_after; }),
                    e.changes.end());
    if (e.changes.empty() && e.capital_before == e.capital_after) t.events.erase(t.events.begin() + at);
    else chronicle_territorial(s_, e);  // ED-3.7: only an operation that changed something enters the chronicle
}

TerritorialEvent& TerritoryScope::event() { return s_.territory.events.at(static_cast<std::size_t>(s_.territory.open)); }

void note_territorial_change(GameState& s, const std::string& province, const ProvinceChange& change) {
    if (change.kind != "owner" && change.kind != "controller") return;
    if (change.from == change.to) return;
    TerritoryState& t = s.territory;
    if (t.open >= 0 && static_cast<std::size_t>(t.open) < t.events.size()) {
        TerritorialEvent& e = t.events[static_cast<std::size_t>(t.open)];
        apply_change(e, s, province, change);
        return;
    }
    // No operation said more: an occupation, a liberation or a change of owner of its own.
    const world::ProvinceState* p = s.campaign.state(province);
    TerritorialEvent e;
    e.day = change.day;
    if (change.kind == "controller") {
        e.category = "military";
        if (change.to.empty()) {
            e.kind = is_rebel_side(change.from) ? "rebel_withdrawal" : "liberation";
            e.state = change.from;
            e.recipient = p ? p->owner : std::string();
            e.cause = "il proprietario riprende il controllo";
        } else {
            e.kind = is_rebel_side(change.to) ? "rebel_control" : "occupation";
            e.state = p ? p->owner : std::string();
            e.recipient = change.to;
            e.cause = is_rebel_side(change.to) ? "presa da un movimento in armi" : "occupazione militare";
        }
    } else {
        e.kind = "transfer";
        e.category = "political";
        e.state = change.from;
        e.recipient = change.to;
        e.cause = "passaggio di proprietà senza causa registrata";
    }
    TerritorialEvent& recorded = push_event(s, std::move(e));
    apply_change(recorded, s, province, change);
    chronicle_territorial(s, recorded);  // ED-3.7: complete as soon as recorded
}

void note_capital_move(GameState& s, const std::string& tag, const std::string& before, const std::string& after, const std::string& cause) {
    TerritoryState& t = s.territory;
    if (t.open >= 0 && static_cast<std::size_t>(t.open) < t.events.size()) {
        TerritorialEvent& e = t.events[static_cast<std::size_t>(t.open)];
        if (e.capital_before.empty() && e.capital_after.empty() && (e.state == tag || e.state.empty())) {
            if (e.state.empty()) e.state = tag;
            e.capital_before = before;
            e.capital_after = after;
            return;
        }
    }
    TerritorialEvent e;
    e.day = s.today;
    e.kind = "capital_moved";
    e.category = "administrative";
    e.state = tag;
    e.cause = cause;
    e.capital_before = before;
    e.capital_after = after;
    chronicle_territorial(s, push_event(s, std::move(e)));  // ED-3.7
}

namespace {

bool event_touches_state(const TerritorialEvent& e, const std::string& tag) {
    if (e.state == tag || e.recipient == tag) return true;
    for (const TerritorialChange& c : e.changes)
        if (c.owner_before == tag || c.owner_after == tag || c.controller_before == tag || c.controller_after == tag) return true;
    return false;
}

}  // namespace

std::vector<const TerritorialEvent*> territorial_events_of_province(const GameState& s, const std::string& province, std::size_t limit) {
    std::vector<const TerritorialEvent*> out;
    for (auto it = s.territory.events.rbegin(); it != s.territory.events.rend(); ++it) {
        if (std::none_of(it->changes.begin(), it->changes.end(), [&](const TerritorialChange& c) { return c.province == province; })) continue;
        out.push_back(&*it);
        if (limit != 0 && out.size() >= limit) break;
    }
    return out;
}

std::vector<const TerritorialEvent*> territorial_events_of_state(const GameState& s, const std::string& tag, std::size_t limit) {
    std::vector<const TerritorialEvent*> out;
    for (auto it = s.territory.events.rbegin(); it != s.territory.events.rend(); ++it) {
        if (!event_touches_state(*it, tag)) continue;
        out.push_back(&*it);
        if (limit != 0 && out.size() >= limit) break;
    }
    return out;
}

std::string territorial_kind_name(const std::string& k) {
    static const std::map<std::string, std::string> names{
        {"cession", "Cessione"},           {"annexation", "Annessione"},          {"independence", "Indipendenza"},
        {"secession", "Secessione"},       {"fragmentation", "Frammentazione"},   {"unification", "Unificazione"},
        {"restoration", "Restaurazione"},  {"incorporation", "Incorporazione"},   {"occupation", "Occupazione"},
        {"liberation", "Liberazione"},     {"rebel_control", "Presa dei ribelli"}, {"control_returned", "Restituzione del controllo"},
        {"rebel_withdrawal", "Ritiro dei ribelli"}, {"capital_moved", "Trasferimento della capitale"}, {"transfer", "Passaggio di proprietà"},
        {"liberate_state", "Liberazione di uno Stato"}, {"return", "Restituzione"}, {"developer", "Modifica dello sviluppatore"}};
    const auto it = names.find(k);
    return it == names.end() ? k : it->second;
}

std::string territorial_category_name(const std::string& c) {
    if (c == "military") return "militare";
    if (c == "diplomatic") return "diplomatica";
    if (c == "political") return "politica";
    if (c == "administrative") return "amministrativa";
    if (c == "dynastic") return "dinastica";
    return c;
}

// --- transfers of sovereignty -----------------------------------------------------------------------------------------

std::string validate_transfer(const GameState& s, const TransferRequest& q) {
    if (q.provinces.empty()) return "nessuna provincia da trasferire";
    if (q.to.empty() || !s.campaign.nation(q.to)) return "destinatario inesistente: " + q.to;
    if (is_dissolved(s, q.to)) return name_of(s, q.to) + " è dissolto";
    std::set<std::string> seen;
    for (const std::string& id : q.provinces) {
        if (!s.campaign.state(id)) return "provincia inesistente: " + id;
        if (!seen.insert(id).second) return "provincia ripetuta: " + id;
    }
    return {};
}

TransferResult transfer_provinces(GameState& s, const TransferRequest& q) {
    TransferResult out;
    out.error = validate_transfer(s, q);
    if (!out.error.empty()) return out;

    // What may change, kept to put it back if anything goes wrong half way.
    struct Saved {
        std::string id;
        world::ProvinceState province;
        std::optional<std::string> taken, ceded;
        std::optional<Occupation> occupation;
    };
    std::vector<Saved> saved;
    for (const std::string& id : q.provinces) {
        if (s.campaign.state(id)->owner == q.to) continue;  // already its own: nothing to move
        Saved v{id, *s.campaign.state(id), {}, {}, {}};
        if (const auto it = s.taken_from.find(id); it != s.taken_from.end()) v.taken = it->second;
        if (const auto it = s.ceded_from.find(id); it != s.ceded_from.end()) v.ceded = it->second;
        if (const auto it = s.occupations.find(id); it != s.occupations.end()) v.occupation = it->second;
        saved.push_back(std::move(v));
    }
    out.ok = true;
    if (saved.empty()) return out;

    std::set<std::string> losers;
    for (const Saved& v : saved) losers.insert(v.province.owner);
    out.losers.assign(losers.begin(), losers.end());
    // They held land until now: ED-3.3 notes a state left without it (exile) only if it knows it held some, which its
    // monthly pass learns at the end of the first month; an annexation in the first days would otherwise go unnoticed.
    for (const std::string& loser : out.losers)
        if (const auto id = s.identities.find(loser); id != s.identities.end()) id->second.ever_held = true;

    TerritorialEvent header;
    header.kind = q.kind;
    header.category = q.category;
    header.state = losers.size() == 1 ? *losers.begin() : std::string();
    header.recipient = q.to;
    header.cause = q.cause;
    header.treaty = q.treaty;
    header.political_event = q.political_event;
    header.source = q.source;
    try {
        TerritoryScope scope(s, header);
        out.event = scope.event().id;
        for (const Saved& v : saved) {
            world::ProvinceState& p = s.campaign.provinces.at(v.id);
            const std::string from = p.owner;
            if (q.cession == CessionMark::Record) s.ceded_from[v.id] = from;
            else if (q.cession == CessionMark::Clear) s.ceded_from.erase(v.id);
            record_province_change(s, v.id, {s.today, "owner", 0, 0, from, q.to});
            p.owner = q.to;
            const bool foreign_enemy = q.keep_foreign_enemy && !p.controller.empty() && p.controller != from && p.controller != q.side && p.controller != q.to &&
                                       at_war(s, p.controller, q.to);
            if (!p.controller.empty() && !foreign_enemy) {
                record_province_change(s, v.id, {s.today, "controller", 0, 0, p.controller, {}});
                p.controller.clear();
            }
            s.taken_from.erase(v.id);
            s.occupations.erase(v.id);
            // A claim obtained is a claim fulfilled.
            if (contains(p.claims, q.to)) end_claim(s, q.to, v.id, "resolved", "ottenuta: " + territorial_kind_name(q.kind));
            out.moved.push_back(v.id);
        }
        s.changes.owners = true;
        if (q.move_capitals)
            for (const std::string& loser : out.losers)
                if (const world::Nation* n = s.campaign.nation(loser); n && contains(out.moved, n->capital))
                    relocate_capital(s, loser, q.cause.empty() ? territorial_kind_name(q.kind) : q.cause, q.source == "treaty" ? "treaty" : "dissolution");
    } catch (...) {
        for (const Saved& v : saved) {
            s.campaign.provinces.at(v.id) = v.province;
            if (v.taken) s.taken_from[v.id] = *v.taken; else s.taken_from.erase(v.id);
            if (v.ceded) s.ceded_from[v.id] = *v.ceded; else s.ceded_from.erase(v.id);
            if (v.occupation) s.occupations[v.id] = *v.occupation; else s.occupations.erase(v.id);
        }
        throw;
    }
    return out;
}


// --- claims -----------------------------------------------------------------------------------------------------------

namespace {

ClaimRecord* active_claim(GameState& s, const std::string& tag, const std::string& province) {
    for (ClaimRecord& c : s.territory.claims)
        if (c.status == "active" && c.tag == tag && c.province == province) return &c;
    return nullptr;
}

// A claim the province lists but the registry does not know: recorded with what can be said of it.
ClaimRecord& register_listed(GameState& s, const std::string& tag, const std::string& province) {
    ClaimRecord c;
    c.id = s.territory.next_claim_id++;
    c.tag = tag;
    c.province = province;
    const bool first_day = s.today == s.start_day;
    c.origin = first_day ? "scenario" : "registry";
    c.reason = first_day ? "rivendicazione dei dati dello scenario" : "rivendicazione precedente al registro territoriale (ED-3.5)";
    c.created = first_day ? s.start_day : s.today;
    s.territory.claims.push_back(std::move(c));
    return s.territory.claims.back();
}

}  // namespace

ClaimResult add_claim(GameState& s, const std::string& tag, const std::string& province, const std::string& origin, const std::string& reason, int expires) {
    world::ProvinceState* p = nullptr;
    if (const auto it = s.campaign.provinces.find(province); it != s.campaign.provinces.end()) p = &it->second;
    if (!p) return {false, "provincia inesistente: " + province, 0};
    if (!s.campaign.nation(tag)) return {false, "Stato inesistente: " + tag, 0};
    if (is_dissolved(s, tag)) return {false, name_of(s, tag) + " è dissolto", 0};
    if (p->owner == tag) return {false, name_of(s, tag) + " possiede già la provincia", 0};
    if (origin.empty() || reason.empty()) return {false, "una rivendicazione richiede origine e motivazione", 0};
    if (contains(p->claims, tag)) return {false, name_of(s, tag) + " la rivendica già", 0};
    if (expires != 0 && expires <= s.today) return {false, "scadenza già trascorsa", 0};
    ClaimRecord c;
    c.id = s.territory.next_claim_id++;
    c.tag = tag;
    c.province = province;
    c.origin = origin;
    c.reason = reason;
    c.created = s.today;
    c.expires = expires;
    s.territory.claims.push_back(c);
    p->claims.push_back(tag);
    return {true, {}, c.id};
}

bool end_claim(GameState& s, const std::string& tag, const std::string& province, const std::string& status, const std::string& resolution) {
    const auto it = s.campaign.provinces.find(province);
    if (it == s.campaign.provinces.end()) return false;
    std::vector<std::string>& listed = it->second.claims;
    if (!contains(listed, tag)) return false;
    ClaimRecord* c = active_claim(s, tag, province);
    if (!c) c = &register_listed(s, tag, province);
    c->status = status;
    c->resolved = s.today;
    c->resolution = resolution;
    listed.erase(std::remove(listed.begin(), listed.end(), tag), listed.end());
    return true;
}

int void_claims_of(GameState& s, const std::string& tag, const std::string& resolution) {
    int n = 0;
    for (auto& [id, p] : s.campaign.provinces)
        if (contains(p.claims, tag) && end_claim(s, tag, id, "void", resolution)) ++n;
    return n;
}

int expire_claims(GameState& s) {
    std::vector<std::pair<std::string, std::string>> due;
    for (const ClaimRecord& c : s.territory.claims)
        if (c.status == "active" && c.expires != 0 && c.expires <= s.today) due.emplace_back(c.tag, c.province);
    int n = 0;
    for (const auto& [tag, province] : due) n += end_claim(s, tag, province, "expired", "scaduta") ? 1 : 0;
    return n;
}

std::vector<const ClaimRecord*> claims_on(const GameState& s, const std::string& province, bool active_only) {
    std::vector<const ClaimRecord*> out;
    for (const ClaimRecord& c : s.territory.claims)
        if (c.province == province && (!active_only || c.status == "active")) out.push_back(&c);
    return out;
}

std::vector<const ClaimRecord*> claims_by(const GameState& s, const std::string& tag, bool active_only) {
    std::vector<const ClaimRecord*> out;
    for (const ClaimRecord& c : s.territory.claims)
        if (c.tag == tag && (!active_only || c.status == "active")) out.push_back(&c);
    return out;
}

std::string claim_origin_name(const std::string& o) {
    if (o == "scenario") return "dati dello scenario";
    if (o == "founding") return "nascita dello Stato";
    if (o == "registry") return "precedente al registro";
    if (o == "migration") return "salvataggio convertito";
    if (o == "developer") return "strumento sviluppatore";
    if (o == "treaty") return "cessione per trattato";      // ED-3.6
    if (o == "restoration") return "restaurazione";
    if (o == "succession") return "successione dinastica";
    return o;
}

// --- control ----------------------------------------------------------------------------------------------------------

TerritorialStatus territorial_status(const GameState& s, const std::string& province) {
    TerritorialStatus st;
    const world::ProvinceState* p = s.campaign.state(province);
    if (!p) return st;
    st.owner = p->owner;
    st.holder = p->controller.empty() ? p->owner : p->controller;
    st.stateless = p->owner.empty();
    st.rebel = !p->controller.empty() && is_rebel_side(p->controller);
    st.occupied = !p->controller.empty() && p->controller != p->owner && !st.rebel;
    const auto d = s.discontent.find(province);
    st.autonomous = !p->local_authority.empty() || (d != s.discontent.end() && d->second.autonomy != 0);  // scenario data, or granted (ED-3.2)
    st.contested = std::any_of(p->claims.begin(), p->claims.end(), [&](const std::string& t) { return t != p->owner; });
    if (st.stateless) {
        st.code = "stateless";
        st.label = "senza Stato";
    } else if (st.rebel) {
        st.code = "rebel";
        st.label = "in mano a " + name_of(s, p->controller);
    } else if (st.occupied) {
        st.code = "occupied";
        st.label = "occupata da " + name_of(s, p->controller);
    } else {
        st.code = "national";
        st.label = "sotto il suo sovrano";
    }
    return st;
}

TerritorySummary territory_summary(const GameState& s, const std::string& tag) {
    TerritorySummary out;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner == tag) {
            ++out.owned;
            if (!p.controller.empty() && p.controller != tag) ++out.held_by_others;
            if (std::any_of(p.claims.begin(), p.claims.end(), [&](const std::string& t) { return t != tag; })) ++out.claimed_on_it;
        } else {
            if (p.controller == tag) ++out.holding_of_others;
            if (contains(p.claims, tag)) ++out.claimed;
        }
    }
    return out;
}

// --- continuity -------------------------------------------------------------------------------------------------------

namespace {

TerritoryShape shape_of(const GameState& s, const world::WorldMap& map, const std::unordered_map<std::string, int>& index, const std::string& tag,
                        const std::vector<std::string>& owned) {
    TerritoryShape out;
    const world::Nation* n = s.campaign.nation(tag);
    const std::string capital = n ? n->capital : std::string();
    std::set<std::string> left(owned.begin(), owned.end());
    auto owner_of = [&](int v) -> const std::string* {
        const world::ProvinceState* p = s.campaign.state(map.provinces[static_cast<std::size_t>(v)].id);
        return p ? &p->owner : nullptr;
    };
    while (!left.empty()) {
        TerritoryPart part;
        std::set<std::string> others;
        bool unowned_neighbour = false;
        std::vector<std::string> stack{*left.begin()};
        left.erase(left.begin());
        while (!stack.empty()) {
            const std::string id = stack.back();
            stack.pop_back();
            part.provinces.push_back(id);
            const auto at = index.find(id);
            if (at == index.end()) continue;  // not on the map: a part of its own
            const world::ProvinceRecord& rec = map.provinces[static_cast<std::size_t>(at->second)];
            if (!rec.sea_zones.empty()) part.coastal = true;
            for (const std::uint32_t nb : rec.neighbors) {
                if (nb >= map.provinces.size()) continue;
                const std::string& nid = map.provinces[nb].id;
                if (left.erase(nid) != 0) {
                    stack.push_back(nid);
                    continue;
                }
                const std::string* o = owner_of(static_cast<int>(nb));
                if (!o) continue;
                if (*o == tag) continue;
                if (o->empty()) unowned_neighbour = true;
                else others.insert(*o);
            }
        }
        std::sort(part.provinces.begin(), part.provinces.end());
        part.capital = !capital.empty() && std::binary_search(part.provinces.begin(), part.provinces.end(), capital);
        if (!part.coastal && !unowned_neighbour && others.size() == 1) {
            part.enclave = true;
            part.surrounded_by = *others.begin();
        }
        out.parts.push_back(std::move(part));
    }
    std::sort(out.parts.begin(), out.parts.end(), [](const TerritoryPart& a, const TerritoryPart& b) {
        if (a.capital != b.capital) return a.capital;
        if (a.provinces.size() != b.provinces.size()) return a.provinces.size() > b.provinces.size();
        return a.provinces.front() < b.provinces.front();
    });
    out.exclaves = out.parts.empty() ? 0 : static_cast<int>(out.parts.size()) - 1;
    for (const TerritoryPart& p : out.parts) out.enclaves += p.enclave ? 1 : 0;
    return out;
}

std::unordered_map<std::string, int> map_index(const world::WorldMap& map) {
    std::unordered_map<std::string, int> index;
    index.reserve(map.provinces.size());
    for (std::size_t i = 0; i < map.provinces.size(); ++i) index.emplace(map.provinces[i].id, static_cast<int>(i));
    return index;
}

}  // namespace

TerritoryShape territory_shape(const GameState& s, const world::WorldMap& map, const std::string& tag) {
    std::vector<std::string> owned;
    for (const auto& [id, p] : s.campaign.provinces)
        if (p.owner == tag) owned.push_back(id);
    if (owned.empty()) return {};
    return shape_of(s, map, map_index(map), tag, owned);
}

std::map<std::string, TerritoryShape> territory_shapes(const GameState& s, const world::WorldMap& map) {
    std::map<std::string, std::vector<std::string>> owned;
    for (const auto& [id, p] : s.campaign.provinces)
        if (!p.owner.empty()) owned[p.owner].push_back(id);
    const auto index = map_index(map);
    std::map<std::string, TerritoryShape> out;
    for (const auto& [tag, provinces] : owned) out.emplace(tag, shape_of(s, map, index, tag, provinces));
    return out;
}

// --- the system -------------------------------------------------------------------------------------------------------

void build_territory(GameState& s) {
    TerritoryState& t = s.territory;
    // A state saved before ED-3.5: its chronology from what province_history kept of owners and controllers.
    if (t.events.empty() && t.next_event_id == 1) {
        struct Seed {
            int day;
            std::string province;
            const ProvinceChange* change;
        };
        std::vector<Seed> seeds;
        for (const auto& [id, line] : s.province_history)
            for (const ProvinceChange& c : line.changes)
                if ((c.kind == "owner" || c.kind == "controller") && c.from != c.to) seeds.push_back({c.day, id, &c});
        std::stable_sort(seeds.begin(), seeds.end(), [](const Seed& a, const Seed& b) { return a.day != b.day ? a.day < b.day : a.province < b.province; });
        for (const Seed& x : seeds) {
            TerritorialEvent e;
            e.day = x.day;
            e.source = "migration";
            e.category = x.change->kind == "owner" ? "political" : "military";
            e.kind = x.change->kind == "owner" ? "transfer" : (x.change->to.empty() ? "liberation" : (is_rebel_side(x.change->to) ? "rebel_control" : "occupation"));
            e.state = x.change->from;
            e.recipient = x.change->to;
            e.cause = "ricostruito dalla cronologia della provincia (salvataggio precedente a ED-3.5)";
            TerritorialChange c;
            c.province = x.province;
            if (x.change->kind == "owner") {
                c.owner_before = x.change->from;
                c.owner_after = x.change->to;
            } else {
                c.controller_before = x.change->from;
                c.controller_after = x.change->to;
            }
            e.changes.push_back(std::move(c));
            push_event(s, std::move(e));
        }
    }
    // Claims listed by the provinces and unknown to the registry; records whose claim is gone from the province end.
    for (const auto& [id, p] : s.campaign.provinces)
        for (const std::string& tag : p.claims)
            if (!active_claim(s, tag, id)) register_listed(s, tag, id);
    for (ClaimRecord& c : t.claims) {
        if (c.status != "active") continue;
        const world::ProvinceState* p = s.campaign.state(c.province);
        if (p && contains(p->claims, c.tag)) continue;
        c.status = "void";
        c.resolved = s.today;
        c.resolution = "non più elencata dalla provincia";
    }
    t.built = true;
}

void install_territory(Simulation& simulation) {
    build_territory(simulation.state());
    simulation.add_system("territory", Phase::Monthly, [](GameState& s, Rng&) { (void)expire_claims(s); });
}

void check_territory(const GameState& s, std::vector<std::string>& out) {
    const TerritoryState& t = s.territory;
    if (t.open != -1) out.push_back("cronologia territoriale: un evento resta aperto");
    std::set<std::uint64_t> ids;
    for (const TerritorialEvent& e : t.events) {
        if (e.id == 0 || e.id >= t.next_event_id || !ids.insert(e.id).second) out.push_back("evento territoriale " + std::to_string(e.id) + ": identificativo non valido o ripetuto");
        for (const TerritorialChange& c : e.changes)
            if (!s.campaign.provinces.count(c.province)) out.push_back("evento territoriale " + std::to_string(e.id) + ": provincia inesistente " + c.province);
    }
    // The chronology agrees with the provinces: the last owner it records is the owner today.
    std::map<std::string, std::string> last_owner;
    std::set<std::pair<std::string, std::string>> lost;  // (province, a state that lost it)
    for (const TerritorialEvent& e : t.events)
        for (const TerritorialChange& c : e.changes)
            if (c.owner_before != c.owner_after) {
                last_owner[c.province] = c.owner_after;
                lost.insert({c.province, c.owner_before});
            }
    for (const auto& [id, owner] : last_owner)
        if (const world::ProvinceState* p = s.campaign.state(id); p && p->owner != owner)
            out.push_back("provincia " + id + ": la cronologia territoriale la dà a " + owner + ", ma è di " + p->owner);
    // A capital lost in play never stays with the loser: relocate_capital gives it another (an occupied one stays). A
    // state left without land has none to give (relocate_capital clears it; a record kept by other paths is harmless).
    std::set<std::string> landed;
    for (const auto& [id, p] : s.campaign.provinces) landed.insert(p.owner);
    for (const world::Nation& n : s.campaign.nations) {
        if (n.capital.empty() || is_dissolved(s, n.tag) || !landed.count(n.tag)) continue;
        const world::ProvinceState* p = s.campaign.state(n.capital);
        if (!p) {
            out.push_back("Stato " + n.tag + ": capitale inesistente " + n.capital);
            continue;
        }
        if (p->owner == n.tag || !lost.count({n.capital, n.tag})) continue;  // its own, or never its own (as the scenario has it)
        out.push_back("Stato " + n.tag + ": la capitale " + n.capital + " è passata a " + p->owner + " senza essere trasferita");
    }
    if (!t.built) return;
    std::set<std::pair<std::string, std::string>> active;
    std::set<std::uint64_t> claim_ids;
    for (const ClaimRecord& c : t.claims) {
        if (c.id == 0 || c.id >= t.next_claim_id || !claim_ids.insert(c.id).second) out.push_back("rivendicazione " + std::to_string(c.id) + ": identificativo non valido o ripetuto");
        if (c.status != "active") continue;
        if (!active.insert({c.tag, c.province}).second) out.push_back("rivendicazione di " + c.tag + " su " + c.province + " registrata due volte");
        const world::ProvinceState* p = s.campaign.state(c.province);
        if (!p || !contains(p->claims, c.tag)) out.push_back("rivendicazione di " + c.tag + " su " + c.province + " attiva nel registro ma non nella provincia");
    }
    for (const auto& [id, p] : s.campaign.provinces)
        for (const std::string& tag : p.claims) {
            if (!active.count({tag, id})) out.push_back("rivendicazione di " + tag + " su " + id + " senza provenienza nel registro");
            if (tag == p.owner) out.push_back("provincia " + id + ": il proprietario " + tag + " la rivendica");
            if (is_dissolved(s, tag)) out.push_back("provincia " + id + ": rivendicata dallo Stato dissolto " + tag);
        }
}

}  // namespace aeternum::sim

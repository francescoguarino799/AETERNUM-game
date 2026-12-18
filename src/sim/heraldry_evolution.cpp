#include "sim/heraldry_evolution.hpp"
#include "sim/chronicle.hpp"

#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "heraldry/heraldry.hpp"
#include "sim/date.hpp"

namespace aeternum::sim {

namespace {

using nlohmann::json;
using heraldry::Composition;

std::string family(const StatehoodRules* r, const std::string& regime) {
    if (!r) return "";
    const RegimeInfo* i = r->regime(regime);
    return i ? i->family : "";
}

std::string regime_of(const GameState& s, const std::string& tag) {
    const auto p = s.polities.find(tag);
    return p == s.polities.end() ? std::string() : p->second.regime;
}

std::string dynasty_of(const GameState& s, const std::string& tag) {
    const auto c = s.courts.find(tag);
    if (c == s.courts.end() || c->second.ruler == 0) return "";
    const auto ch = s.characters.find(c->second.ruler);
    return ch == s.characters.end() ? std::string() : ch->second.dynasty;
}

std::string ornament_for(const HeraldryRules& r, const StatehoodRules* st, const std::string& regime) {
    if (const auto it = r.ornaments.find(regime); it != r.ornaments.end()) return it->second;
    if (const auto it = r.ornaments.find(family(st, regime)); it != r.ornaments.end()) return it->second;
    return "";
}

std::string name_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

std::array<std::uint8_t, 3> colour_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->color : std::array<std::uint8_t, 3>{128, 128, 128};
}

HeraldicVersion* current_mut(GameState& s, const std::string& tag) {
    HeraldryState& h = s.heraldry;
    const auto i = h.of_state.find(tag);
    if (i == h.of_state.end()) return nullptr;
    const auto id = h.identities.find(i->second);
    if (id == h.identities.end() || id->second.versions.empty()) return nullptr;
    const auto v = h.versions.find(id->second.versions.back());
    return v == h.versions.end() ? nullptr : &v->second;
}

HeraldicIdentity& new_identity(GameState& s, const std::string& tag, const std::string& tradition) {
    HeraldryState& h = s.heraldry;
    HeraldicIdentity id;
    id.id = h.next_identity++;
    id.states = {tag};
    id.tradition = tradition.empty() ? "roundel" : tradition;
    h.of_state[tag] = id.id;
    return h.identities[id.id] = std::move(id);
}

// Adds a version to the identity of `tag`, closing the one before; the notice goes to the journal when `notice` is set.
HeraldicVersion& adopt(GameState& s, const std::string& tag, HeraldicVersion v, int day, const std::string& notice_kind, const std::string& notice) {
    HeraldryState& h = s.heraldry;
    HeraldicIdentity& id = h.identities.at(h.of_state.at(tag));
    v.id = h.next_version++;
    v.identity = id.id;
    v.state = tag;
    v.adopted = day;
    if (!id.versions.empty()) {
        HeraldicVersion& last = h.versions.at(id.versions.back());
        if (!last.closed) {
            last.closed = true;
            last.ended = day;
            if (last.end_cause.empty()) last.end_cause = "sostituito: " + change_label(v.change);
        }
        last.next = v.id;
        v.previous = last.id;
    }
    if (std::find(id.states.begin(), id.states.end(), tag) == id.states.end()) id.states.push_back(tag);
    id.versions.push_back(v.id);
    ++h.revision;
    if (!notice.empty()) s.log.push_back({s.today, notice_kind, tag, notice});
    HeraldicVersion& adopted = h.versions[v.id] = std::move(v);
    chronicle_heraldry(s, adopted);  // ED-3.7
    return adopted;
}

// --- composition helpers ---------------------------------------------------------------------------------------------
std::vector<std::pair<std::string, Composition>> active_compositions(const GameState& s, const std::string& except) {
    std::vector<std::pair<std::string, Composition>> out;
    for (const auto& [tag, iid] : s.heraldry.of_state) {
        if (tag == except) continue;
        const auto id = s.heraldry.identities.find(iid);
        if (id == s.heraldry.identities.end() || id->second.versions.empty()) continue;
        const HeraldicVersion& v = s.heraldry.versions.at(id->second.versions.back());
        if (v.closed || v.composition.empty() || v.state != tag) continue;
        if (auto c = Composition::from_key(v.composition)) out.emplace_back(tag, *c);
    }
    return out;
}

std::set<std::string> related_states(const GameState& s, const std::string& tag) {
    std::set<std::string> out;
    const auto id = s.identities.find(tag);
    if (id == s.identities.end()) return out;
    for (const std::string& p : id->second.predecessors) {
        out.insert(p);
        if (const auto pid = s.identities.find(p); pid != s.identities.end())
            for (const std::string& sib : pid->second.successors)
                if (sib != tag) out.insert(sib);
    }
    for (const std::string& x : id->second.successors) out.insert(x);
    return out;
}

// Arms of a house: the registry's when the house's state has them, else an original composition made once.
DynasticArms& house_arms(GameState& s, const HeraldryRules& r, const std::string& dynasty, const std::string& tradition, int day) {
    auto it = s.heraldry.houses.find(dynasty);
    if (it != s.heraldry.houses.end()) return it->second;
    DynasticArms a;
    a.dynasty = dynasty;
    a.adopted = day;
    heraldry::GenerateInput in;
    in.tradition = tradition == "seal" ? "seal" : tradition;
    in.mode = "dynastic";
    in.seed = heraldry::hash_text("house:" + dynasty, s.seed);
    // The house's colour: from its id (houses have no map colour).
    const std::uint64_t hc = heraldry::hash_text(dynasty, 7);
    in.colour = {static_cast<std::uint8_t>(hc & 0xFF), static_cast<std::uint8_t>((hc >> 8) & 0xFF), static_cast<std::uint8_t>((hc >> 16) & 0xFF)};
    a.composition = heraldry::generate(r.catalog, in).composition.key();
    a.provenance = "original";
    return s.heraldry.houses[dynasty] = std::move(a);
}

// An original (or derived) composition for `tag`, the least like the active identities within the attempts.
Composition compose(GameState& s, const HeraldryRules& r, const std::string& tag, const std::string& purpose, heraldry::GenerateInput in) {
    const auto pool = active_compositions(s, tag);
    const std::set<std::string> related = related_states(s, tag);
    std::optional<Composition> previous;
    if (const HeraldicVersion* cur = current_mut(s, tag); cur && !cur->composition.empty()) previous = Composition::from_key(cur->composition);
    Composition best;
    double best_excess = 1e9;
    for (int attempt = 0; attempt < std::max(1, r.attempts); ++attempt) {
        in.seed = heraldry::hash_text(tag + ":" + purpose + ":" + std::to_string(attempt), s.seed);
        const Composition c = heraldry::generate(r.catalog, in).composition;
        double excess = 0;
        for (const auto& [other, oc] : pool) {
            const double limit = related.count(other) ? r.max_related : r.max_global;
            excess = std::max(excess, heraldry::similarity(c, oc) - limit);
        }
        if (previous) excess = std::max(excess, heraldry::similarity(c, *previous) - r.max_related);
        if (excess <= 0) return c;
        if (excess < best_excess) best_excess = excess, best = c;
    }
    return best;
}

std::string tradition_of(const GameState& s, const std::string& tag) {
    const auto i = s.heraldry.of_state.find(tag);
    if (i == s.heraldry.of_state.end()) return "";
    const auto id = s.heraldry.identities.find(i->second);
    return id == s.heraldry.identities.end() ? std::string() : id->second.tradition;
}

std::string inescutcheon_for(GameState& s, const HeraldryRules& r, const StatehoodRules* st, const std::string& tag, const std::string& regime, int day) {
    if (!r.dynastic_inescutcheon || family(st, regime) != "monarchy") return "";
    const std::string d = dynasty_of(s, tag);
    if (d.empty()) return "";
    DynasticArms& a = house_arms(s, r, d, "shield", day);
    if (a.composition.empty()) return "";
    auto c = Composition::from_key(a.composition);
    if (!c) return "";
    c->tradition = "shield";
    c->inescutcheon.clear();
    return c->key();
}

// --- the version built from a founding -----------------------------------------------------------------------------
void found(GameState& s, const HeraldryRules& r, const StatehoodRules* st, const PoliticalEvent& e, bool definitive) {
    const std::string& tag = e.state;
    const auto idit = s.identities.find(tag);
    if (idit == s.identities.end()) return;
    const StateIdentity& id = idit->second;
    // Its tradition: the predecessor's (the first of them), else neutral.
    std::string tradition;
    for (const std::string& p : id.predecessors)
        if (tradition.empty()) tradition = tradition_of(s, p);
    if (tradition.empty()) tradition = "roundel";
    if (!s.heraldry.of_state.count(tag)) new_identity(s, tag, tradition);
    const std::string regime = regime_of(s, tag);
    HeraldicVersion v;
    v.regime = regime;
    v.dynasty = dynasty_of(s, tag);
    v.government = id.government;
    v.event = e.id;
    v.ornament = ornament_for(r, st, regime);
    // The house it is founded under opens its chronology of houses (once: the end of a provisional identity is no founding).
    bool reigning = false;
    for (const DynasticTenure& x : s.heraldry.tenures) reigning = reigning || (x.state == tag && !x.closed);
    if (!v.dynasty.empty() && !reigning) {
        DynasticTenure t;
        t.state = tag;
        t.dynasty = v.dynasty;
        t.from = e.day;
        t.cause = "casa del fondatore";
        s.heraldry.tenures.push_back(t);
    }
    // A state with no head and a provisional government starts with a provisional identity (data/rules/heraldry.json
    // "provisional_months"), replaced by its definitive one when its order settles.
    const bool headless = !s.courts.count(tag) || s.courts.at(tag).ruler == 0;
    if (!definitive && headless && regime == "provisional_government") {
        v.provenance = "provisional";
        v.change = "founding";
        v.cause = "governo provvisorio senza capo: identità provvisoria finché lo Stato non ha un ordine stabile";
        adopt(s, tag, std::move(v), e.day, "heraldry_adopted", name_of(s, tag) + " adotta un'insegna provvisoria");
        return;
    }
    std::string method = r.founding.count(id.origin) ? r.founding.at(id.origin) : std::string("derived");
    if (id.continuity == "claimed" && method == "derived") method = r.claimed;
    heraldry::GenerateInput in;
    in.tradition = tradition;
    in.colour = colour_of(s, tag);
    in.second = id.colors;
    in.inescutcheon = inescutcheon_for(s, r, st, tag, regime, e.day);
    const std::string first = id.predecessors.empty() ? std::string() : id.predecessors.front();
    // Unifications keep their predecessors' versions closed: the last version of each identity is what they bore.
    const auto pred_composition = [&](const std::string& p) -> std::optional<Composition> {
        const auto pi = s.heraldry.of_state.find(p);
        if (pi == s.heraldry.of_state.end()) return std::nullopt;
        const HeraldicIdentity& hid = s.heraldry.identities.at(pi->second);
        for (auto it = hid.versions.rbegin(); it != hid.versions.rend(); ++it) {
            const HeraldicVersion& pv = s.heraldry.versions.at(*it);
            if (pv.state != p) continue;
            if (!pv.composition.empty()) return Composition::from_key(pv.composition);
            break;
        }
        return std::nullopt;
    };
    std::string derived;
    if (method == "movement") {
        const auto m = s.heraldry.movements.find(id.origin_movement);
        if (m != s.heraldry.movements.end()) {
            in.mode = "movement";
            in.base = Composition::from_key(m->second.composition);
            derived = "movimento " + std::to_string(id.origin_movement);
            v.provenance = "derived";
            v.cause = "il simbolo del movimento che ha fondato lo Stato diventa il suo emblema nazionale";
        } else {
            method = "derived";
        }
    }
    if (method == "union" && id.predecessors.size() >= 2) {
        const auto a = pred_composition(id.predecessors[0]), b = pred_composition(id.predecessors[1]);
        if (a && b) {
            in.mode = "union";
            in.base = a;
            in.other = b;
            v.provenance = "derived";
            derived = id.predecessors[0] + " + " + id.predecessors[1];
            v.cause = "unione: i primi smalti dei due predecessori e la figura del primo, non tutti gli elementi di entrambi";
        } else {
            // Historical images cannot be combined: a new original identity with both states' colours.
            in.mode = "original";
            in.colour = colour_of(s, id.predecessors[0]);
            in.second = colour_of(s, id.predecessors[1]);
            v.provenance = "original";
            derived = id.predecessors[0] + " + " + id.predecessors[1] + " (colori)";
            v.cause = "unione di Stati con simboli storici: le immagini storiche non si combinano, nuova identità originale con i colori di entrambi";
        }
    } else if (method == "derived" || method == "claimed") {
        const auto base = first.empty() ? std::nullopt : pred_composition(first);
        if (base) {
            in.mode = method;
            in.base = base;
            v.provenance = "derived";
            derived = first;
            v.cause = method == "claimed" ? "rivendica la continuità del predecessore: ne conserva figura e smalti, cambia la struttura"
                                          : "deriva dal predecessore gli smalti, con una figura o una struttura propria";
        } else {
            in.mode = "original";
            in.second = first.empty() ? id.colors : colour_of(s, first);
            v.provenance = first.empty() ? "original" : "derived";
            derived = first.empty() ? std::string() : first + " (colori)";
            v.cause = first.empty() ? "nessun predecessore: identità originale"
                                    : "il predecessore ha un simbolo storico, che non si scompone: nuova composizione con il colore del predecessore, non la sua figura";
        }
    } else if (method == "original" || in.mode.empty() || in.mode == "original") {
        if (v.provenance.empty()) {
            in.mode = "original";
            v.provenance = "original";
            v.cause = "identità originale AETERNUM";
        }
    }
    const Composition c = compose(s, r, tag, "found:" + std::to_string(e.id), in);
    v.composition = c.key();
    v.flag = "composition";
    v.derived_from = derived;
    v.change = definitive ? "provisional_end" : (id.origin == "unification" ? "unification" : "founding");
    if (definitive) v.cause = "fine dell'identità provvisoria: " + v.cause;
    const std::string what = v.provenance == "derived" ? "un'identità derivata" : "un'identità originale";
    adopt(s, tag, std::move(v), e.day, "heraldry_adopted", name_of(s, tag) + " adotta " + what + " (" + heraldry::describe(r.catalog, c) + ")");
}

// --- restoration ------------------------------------------------------------------------------------------------------
void restore(GameState& s, const HeraldryRules& r, const StatehoodRules* st, const PoliticalEvent& e) {
    const std::string& tag = e.state;
    const auto idit = s.identities.find(tag);
    if (idit == s.identities.end()) return;
    const std::string old = idit->second.continuity_of;
    const auto oi = s.heraldry.of_state.find(old);
    if (old.empty() || oi == s.heraldry.of_state.end()) return;
    HeraldicIdentity& hid = s.heraldry.identities.at(oi->second);
    if (hid.versions.empty()) return;
    // The version the old state bore when it ended: its last.
    const HeraldicVersion& last = s.heraldry.versions.at(hid.versions.back());
    s.heraldry.of_state[tag] = hid.id;
    HeraldicVersion v;
    v.provenance = last.provenance == "provisional" ? "provisional" : "restored";
    v.asset = last.asset;
    v.composition = last.composition;
    v.flag = last.flag;
    v.restored_from = last.id;
    v.regime = regime_of(s, tag);
    v.ornament = ornament_for(r, st, v.regime);  // the arms are the old ones, the ornament is of the regime it has now
    v.dynasty = dynasty_of(s, tag);
    v.event = e.id;
    v.change = "restoration";
    v.derived_from = old;
    v.cause = "restaurazione di " + name_of(s, old) + ": ripresa la versione " + version_code(last.id) + " che lo Stato portava quando cessò";
    adopt(s, tag, std::move(v), e.day, "heraldry_adopted", name_of(s, tag) + (name_of(s, tag) == name_of(s, old) ? std::string(" riprende il suo stemma di prima della dissoluzione") : " riprende lo stemma di " + name_of(s, old)));
}

// --- regime ---------------------------------------------------------------------------------------------------------
void regime_changed(GameState& s, const HeraldryRules& r, const StatehoodRules* st, const PoliticalEvent& e) {
    const std::string& tag = e.state;
    HeraldicVersion* cur = current_mut(s, tag);
    if (!cur || cur->closed) return;
    if (cur->provenance == "provisional" && e.regime_before == "provisional_government" && e.regime_after != "provisional_government") {
        PoliticalEvent founding = e;
        found(s, r, st, founding, true);
        return;
    }
    const std::string fb = family(st, e.regime_before), fa = family(st, e.regime_after);
    const HeraldryRegimeRule* rule = nullptr;
    for (const HeraldryRegimeRule& x : r.regime_change) {
        if (!x.to.empty() && x.to != e.regime_after) continue;
        if (!x.from_family.empty() && x.from_family != fb) continue;
        if (!x.to_family.empty() && x.to_family != fa) continue;
        if (x.same_family && fb != fa) continue;
        rule = &x;
        break;
    }
    if (!rule || rule->action == "none") return;
    const std::string ornament = ornament_for(r, st, e.regime_after);
    const std::string action = rule->action;
    if (action == "restore_or_variant") {
        // A version of the same identity borne under the family the state returns to: the most recent one.
        const HeraldicIdentity& hid = s.heraldry.identities.at(s.heraldry.of_state.at(tag));
        for (auto it = hid.versions.rbegin(); it != hid.versions.rend(); ++it) {
            const HeraldicVersion& old = s.heraldry.versions.at(*it);
            if (old.id == cur->id || family(st, old.regime) != fa || old.provenance == "provisional") continue;
            HeraldicVersion v;
            v.provenance = "restored";
            v.asset = old.asset;
            v.composition = old.composition;
            v.flag = old.flag;
            v.ornament = ornament;
            v.restored_from = old.id;
            v.regime = e.regime_after;
            v.dynasty = dynasty_of(s, tag);
            v.government = e.government_after;
            v.event = e.id;
            v.change = "restoration";
            v.cause = rule->why + ": ripresa la versione " + version_code(old.id);
            adopt(s, tag, std::move(v), e.day, "heraldry_adopted", name_of(s, tag) + " ripristina lo stemma del " + std::string(fa == "monarchy" ? "regno" : "regime") + " precedente");
            return;
        }
    }
    HeraldicVersion v;
    v.regime = e.regime_after;
    v.dynasty = dynasty_of(s, tag);
    v.government = e.government_after;
    v.event = e.id;
    v.ornament = ornament;
    if (action == "new_emblem") {
        heraldry::GenerateInput in;
        in.tradition = tradition_of(s, tag);
        in.colour = colour_of(s, tag);
        if (const auto idit = s.identities.find(tag); idit != s.identities.end()) in.second = idit->second.colors;
        auto base = cur->composition.empty() ? std::nullopt : Composition::from_key(cur->composition);
        in.mode = base ? "derived" : "original";
        in.base = base;
        const Composition c = compose(s, r, tag, "regime:" + std::to_string(e.id), in);
        v.composition = c.key();
        v.flag = "composition";
        v.provenance = base ? "derived" : "original";
        v.derived_from = base ? tag + " " + version_code(cur->id) : std::string();  // its own previous arms
        v.change = "new_emblem";
        v.cause = rule->why + (cur->asset.empty() ? std::string() : "; il simbolo storico resta nell'archivio, non è modificato");
        adopt(s, tag, std::move(v), e.day, "heraldry_adopted", name_of(s, tag) + ": la rivoluzione adotta una nuova identità (" + heraldry::describe(r.catalog, c) + ")");
        return;
    }
    // An institutional variant: the same symbol, the ornament of the new order; a composition loses or gains the arms of
    // the house on the whole as the state stops or starts being a monarchy.
    v.provenance = cur->provenance == "restored" ? "restored" : cur->provenance;
    v.asset = cur->asset;
    v.flag = cur->flag;
    v.restored_from = cur->restored_from;
    v.derived_from = cur->derived_from;
    if (!cur->composition.empty()) {
        if (auto c = Composition::from_key(cur->composition)) {
            c->inescutcheon = inescutcheon_for(s, r, st, tag, e.regime_after, e.day);
            v.composition = c->key();
        }
    }
    if (v.ornament == cur->ornament && v.composition == cur->composition) return;  // nothing visible changes: no version
    v.change = "institutional_variant";
    v.cause = rule->why;
    adopt(s, tag, std::move(v), e.day, "heraldry_changed", name_of(s, tag) + ": variante istituzionale dello stemma (" + rule->why + ")");
}

// --- houses ---------------------------------------------------------------------------------------------------------
void dynasty_changed(GameState& s, const HeraldryRules& r, const StatehoodRules* st, const PoliticalEvent& e) {
    const std::string& tag = e.state;
    // The chronology of houses.
    for (auto it = s.heraldry.tenures.rbegin(); it != s.heraldry.tenures.rend(); ++it)
        if (it->state == tag && !it->closed) {
            it->closed = true;
            it->to = e.day;
            break;
        }
    const auto court = s.courts.find(tag);
    const bool contested = court != s.courts.end() && (court->second.claim == "crisis" || court->second.claim == "usurper");
    bool restored = false;
    for (const DynasticTenure& t : s.heraldry.tenures)
        if (t.state == tag && t.dynasty == e.dynasty_after) restored = true;
    DynasticTenure t;
    t.state = tag;
    t.dynasty = e.dynasty_after;
    t.from = e.day;
    t.contested = contested;
    t.cause = e.cause;
    s.heraldry.tenures.push_back(t);
    DynasticArms& arms = house_arms(s, r, e.dynasty_after, "shield", e.day);
    if (restored) arms.restored = true;
    ++s.heraldry.revision;
    // The state's emblem changes only where it carries the arms of the house (an original composition of a monarchy).
    HeraldicVersion* cur = current_mut(s, tag);
    if (!cur || cur->closed || cur->composition.empty()) return;
    auto c = Composition::from_key(cur->composition);
    if (!c || c->inescutcheon.empty()) return;
    const std::string inner = inescutcheon_for(s, r, st, tag, regime_of(s, tag), e.day);
    if (inner.empty() || inner == c->inescutcheon) return;
    c->inescutcheon = inner;
    HeraldicVersion v;
    v.provenance = cur->provenance;  // the national arms are the same: their provenance too
    v.composition = c->key();
    v.flag = cur->flag;
    v.ornament = cur->ornament;
    v.regime = regime_of(s, tag);
    v.dynasty = e.dynasty_after;
    v.government = e.government_after;
    v.event = e.id;
    v.change = "dynastic";
    v.derived_from = cur->derived_from;
    v.cause = std::string(restored ? "torna al trono una casa che vi aveva già regnato" : "una nuova casa sale al trono") +
              ": cambia lo scudetto della casa, lo stemma nazionale resta";
    adopt(s, tag, std::move(v), e.day, "heraldry_changed", name_of(s, tag) + ": lo stemma porta ora le armi della nuova casa regnante");
}

void close_identity(GameState& s, const std::string& tag, int day, const std::string& why) {
    HeraldicVersion* cur = current_mut(s, tag);
    if (!cur || cur->closed || cur->state != tag) return;
    cur->closed = true;
    cur->ended = day;
    cur->end_cause = why;
    ++s.heraldry.revision;
}

void movement_symbol(GameState& s, const HeraldryRules& r, const PoliticalEvent& e) {
    if (e.movement == 0 || s.heraldry.movements.count(e.movement)) return;
    const auto m = s.movements.find(e.movement);
    if (m == s.movements.end()) return;
    MovementSymbol ms;
    ms.movement = e.movement;
    ms.orientation = m->second.kind;
    ms.territory = m->second.origin;
    ms.adopted = e.day;
    heraldry::GenerateInput in;
    in.tradition = tradition_of(s, m->second.state);
    if (in.tradition.empty()) in.tradition = "roundel";
    in.mode = "original";
    // Its own colour, from its id and kind: never the state's (it rises against it).
    const std::uint64_t hc = heraldry::hash_text(m->second.kind + ":" + std::to_string(e.movement), s.seed);
    in.colour = {static_cast<std::uint8_t>(hc & 0xFF), static_cast<std::uint8_t>((hc >> 8) & 0xFF), static_cast<std::uint8_t>((hc >> 16) & 0xFF)};
    const std::string state_colour = heraldry::nearest_tincture(r.catalog, colour_of(s, m->second.state), "colour");
    for (int i = 0; i < 6 && heraldry::nearest_tincture(r.catalog, in.colour, "colour") == state_colour; ++i)
        in.colour = {static_cast<std::uint8_t>(in.colour[1] + 61), static_cast<std::uint8_t>(in.colour[2] + 113), static_cast<std::uint8_t>(in.colour[0] + 29)};
    in.seed = heraldry::hash_text("movement:" + std::to_string(e.movement), s.seed);
    ms.composition = heraldry::generate(r.catalog, in).composition.key();
    s.heraldry.movements[e.movement] = std::move(ms);
    ++s.heraldry.revision;
}

void apply(GameState& s, const HeraldryRules& r, const StatehoodRules* st, const PoliticalEvent& e) {
    const std::string& k = e.kind;
    if (k == "succession") {
        if (!e.dynasty_after.empty() && e.dynasty_after != e.dynasty_before) dynasty_changed(s, r, st, e);
    } else if (k == "dynasty_extinct") {
        if (!e.dynasty_before.empty()) {
            auto it = s.heraldry.houses.find(e.dynasty_before);
            if (it == s.heraldry.houses.end()) {
                DynasticArms a;
                a.dynasty = e.dynasty_before;
                a.provenance = "none";
                it = s.heraldry.houses.emplace(e.dynasty_before, a).first;
            }
            it->second.extinct = e.day;
            ++s.heraldry.revision;
        }
    } else if (k == "regime") {
        regime_changed(s, r, st, e);
    } else if (k == "state_founded") {
        found(s, r, st, e, false);
    } else if (k == "restoration") {
        restore(s, r, st, e);
    } else if (k == "state_dissolved") {
        close_identity(s, e.state, e.day, "lo Stato è cessato: " + e.cause + " — l'identità resta nell'archivio");
    } else if (k == "absorbed") {
        close_identity(s, e.state, e.day, "unito a un altro Stato: " + e.cause + " — l'identità resta nell'archivio");
    }
    if (std::find(r.movement_events.begin(), r.movement_events.end(), k) != r.movement_events.end()) movement_symbol(s, r, e);
}

}  // namespace

// --- loading ------------------------------------------------------------------------------------------------------------
std::optional<HeraldryRules> load_heraldry_rules(const std::filesystem::path& rules_file, const std::filesystem::path& catalog_file,
                                                 const std::filesystem::path& registry_file, geo::IssueLog& log) {
    HeraldryRules r;
    auto catalog = heraldry::load_catalog(catalog_file, log);
    if (!catalog) return std::nullopt;
    r.catalog = std::move(*catalog);
    std::ifstream in(rules_file, std::ios::binary);
    if (!in) {
        log.error("heraldry.rules", rules_file.generic_string() + ": cannot open");
        return std::nullopt;
    }
    try {
        const json j = json::parse(in);
        r.provisional_months = j.value("provisional_months", r.provisional_months);
        if (const auto sim = j.find("similarity"); sim != j.end()) {
            r.max_global = sim->value("max_global", r.max_global);
            r.max_related = sim->value("max_related", r.max_related);
            r.attempts = sim->value("attempts", r.attempts);
        }
        r.ornaments = j.value("ornaments", r.ornaments);
        r.dynastic_inescutcheon = j.value("dynastic_inescutcheon", r.dynastic_inescutcheon);
        for (const json& x : j.at("regime_change")) {
            HeraldryRegimeRule rule;
            rule.to = x.value("to", "");
            rule.from_family = x.value("from_family", "");
            rule.to_family = x.value("to_family", "");
            rule.same_family = x.value("same_family", false);
            rule.action = x.at("action");
            rule.why = x.value("why", "");
            if (rule.action != "none" && rule.action != "institutional_variant" && rule.action != "new_emblem" && rule.action != "restore_or_variant") {
                log.error("heraldry.rules", "heraldry.json: unknown regime action '" + rule.action + "'");
                return std::nullopt;
            }
            r.regime_change.push_back(std::move(rule));
        }
        r.founding = j.at("founding").get<std::map<std::string, std::string>>();
        r.claimed = j.value("claimed_continuity", r.claimed);
        r.movement_events = j.value("movement_symbol_events", std::vector<std::string>{});
    } catch (const std::exception& e) {
        log.error("heraldry.rules", rules_file.generic_string() + ": " + e.what());
        return std::nullopt;
    }
    // What the registry says of the scenario's symbols (no image is decoded).
    geo::IssueLog registry_log;
    if (const auto reg = heraldry::load_registry(registry_file, registry_log)) {
        for (const auto& [entity, rec] : reg->records) {
            const heraldry::Symbol* p = heraldry::primary_symbol(rec);
            if (!p) continue;
            HeraldryBase b;
            switch (p->kind) {
                case heraldry::Kind::CoatOfArms: b.tradition = "shield"; break;
                case heraldry::Kind::Flag: b.tradition = "banner"; break;
                case heraldry::Kind::Seal: b.tradition = "seal"; break;
                case heraldry::Kind::Emblem: b.tradition = "roundel"; break;
            }
            const auto prov = [](heraldry::DesignType d) {
                switch (d) {
                    case heraldry::DesignType::Historical: return std::string("historical");
                    case heraldry::DesignType::AiOriginal: return std::string("original");
                    case heraldry::DesignType::AiReconstruction: return std::string("generated");
                    case heraldry::DesignType::Provisional: return std::string("provisional");
                    default: return std::string("reconstruction");
                }
            };
            b.provenance = prov(p->design);
            for (const heraldry::Symbol& sym : rec.symbols) {
                if (sym.role == heraldry::Role::State && sym.kind == heraldry::Kind::Flag) b.flag = true;
                if (sym.role == heraldry::Role::Dynastic && !b.dynastic) {
                    b.dynastic = true;
                    b.dynastic_provenance = prov(sym.design);
                }
            }
            r.base[entity] = std::move(b);
        }
    } else {
        log.warn("heraldry.registry", registry_file.generic_string() + ": registry not read; the scenario's states start with an unknown provenance");
    }
    return r;
}

// --- building -----------------------------------------------------------------------------------------------------------
void build_heraldry(GameState& s, const HeraldryRules& r, const StatehoodRules* st) {
    if (s.heraldry.built) {
        // ED-3.9: saves before it called the Figma AI drawings "reconstruction"; the registry now says what they are.
        for (auto& [vid, v] : s.heraldry.versions) {
            if (!v.initial || v.provenance != "reconstruction") continue;
            const world::Nation* n = s.campaign.nation(v.state);
            const auto base = n ? r.base.find(n->entity_id) : r.base.end();
            if (base != r.base.end() && base->second.provenance == "generated") v.provenance = "generated";
        }
        return;
    }
    HeraldryState& h = s.heraldry;
    for (const world::Nation& n : s.campaign.nations) {
        const StateIdentity* id = s.identities.count(n.tag) ? &s.identities.at(n.tag) : nullptr;
        const auto base = r.base.find(n.entity_id);
        std::string tradition = base != r.base.end() ? base->second.tradition : std::string();
        if (tradition.empty() && id)
            for (const std::string& p : id->predecessors)
                if (tradition.empty()) tradition = tradition_of(s, p);
        // A restored state continues the identity of the state it restores (ED-3.3 saves).
        if (id && id->dynamic && id->emblem_kind == "restored" && !id->continuity_of.empty() && h.of_state.count(id->continuity_of))
            h.of_state[n.tag] = h.of_state.at(id->continuity_of);
        else
            new_identity(s, n.tag, tradition);
        HeraldicVersion v;
        v.initial = true;
        v.regime = regime_of(s, n.tag);
        v.dynasty = dynasty_of(s, n.tag);
        v.government = id ? id->government : 0;
        v.ornament = ornament_for(r, st, v.regime);
        v.change = "initial";
        if (id && id->dynamic) {
            const bool restored = id->emblem_kind == "restored";
            v.provenance = restored ? "restored" : "provisional";
            v.asset = restored ? id->symbol : std::string();
            v.flag = restored && r.base.count(id->symbol) && r.base.at(id->symbol).flag ? "registry" : "";
            v.derived_from = restored ? id->continuity_of : std::string();
            v.cause = restored ? "Stato restaurato prima di ED-3.4: simbolo dello Stato restaurato" : "Stato nato in partita prima di ED-3.4: identità provvisoria";
            v.adopted = id->founded;
        } else if (base != r.base.end()) {
            v.provenance = base->second.provenance;
            v.asset = n.entity_id;
            v.flag = base->second.flag ? "registry" : "";
            v.cause = "simbolo del registro araldico in uso all'inizio della partita";
        } else {
            v.provenance = "provisional";
            v.cause = "nessun simbolo nel registro: insegna provvisoria";
        }
        const int day = v.adopted;
        HeraldicVersion& made = adopt(s, n.tag, std::move(v), day, "", "");
        made.initial = true;
        if (id && id->dissolved != 0) {
            made.closed = true;
            made.ended = id->dissolved;
            made.end_cause = "lo Stato è cessato: " + id->dissolution_cause;
        }
        // The houses on the thrones at the start, and the registry's arms of the house where it has them.
        if (!made.dynasty.empty()) {
            DynasticTenure t;
            t.state = n.tag;
            t.dynasty = made.dynasty;
            t.initial = true;
            t.cause = "sul trono all'inizio della partita";
            h.tenures.push_back(t);
            if (base != r.base.end() && base->second.dynastic && !h.houses.count(made.dynasty)) {
                DynasticArms a;
                a.dynasty = made.dynasty;
                a.asset = n.entity_id;
                a.provenance = base->second.dynastic_provenance;
                h.houses[made.dynasty] = a;
            }
        }
    }
    h.last_event = s.next_political_event_id > 0 ? s.next_political_event_id - 1 : 0;  // events before are history, not changes
    h.months_seen = s.months_run;
    h.built = true;
    ++h.revision;
}

int heraldry_update(GameState& s, const HeraldryRules& r, const StatehoodRules* st) {
    HeraldryState& h = s.heraldry;
    if (!h.built) return 0;
    const std::uint64_t versions_before = h.next_version;
    // New events: ids grow with the vector, so the first unread one is found by its id.
    if (!s.political_events.empty() && s.political_events.back().id > h.last_event) {
        auto it = std::upper_bound(s.political_events.begin(), s.political_events.end(), h.last_event,
                                   [](std::uint64_t id, const PoliticalEvent& e) { return id < e.id; });
        for (; it != s.political_events.end(); ++it) {
            h.last_event = it->id;
            // A state founded after the identities were built and not yet known to the heraldry.
            apply(s, r, st, *it);
        }
    }
    // States that appeared without a founding event (tests, tools): an identity of their own, provisional.
    if (h.of_state.size() < s.campaign.nations.size())
        for (const world::Nation& n : s.campaign.nations)
            if (!h.of_state.count(n.tag)) {
                new_identity(s, n.tag, "roundel");
                HeraldicVersion v;
                v.provenance = "provisional";
                v.change = "initial";
                v.cause = "Stato senza evento di fondazione registrato: insegna provvisoria";
                adopt(s, n.tag, std::move(v), s.today, "", "");
            }
    // Once a month: provisional identities whose time is up get their definitive one.
    if (h.months_seen != s.months_run) {
        h.months_seen = s.months_run;
        std::vector<std::string> due;
        for (const auto& [tag, iid] : h.of_state) {
            const HeraldicIdentity& id = h.identities.at(iid);
            if (id.versions.empty()) continue;
            const HeraldicVersion& v = h.versions.at(id.versions.back());
            if (v.state == tag && !v.closed && v.provenance == "provisional" && v.change == "founding" && s.today - v.adopted >= r.provisional_months * 30) due.push_back(tag);
        }
        for (const std::string& tag : due) {
            PoliticalEvent e;
            e.state = tag;
            e.day = s.today;
            found(s, r, st, e, true);
        }
    }
    return static_cast<int>(h.next_version - versions_before);
}

void install_heraldry(Simulation& simulation, std::shared_ptr<const HeraldryRules> rules, std::shared_ptr<const StatehoodRules> statehood) {
    build_heraldry(simulation.state(), *rules, statehood.get());
    simulation.add_system("heraldry", Phase::Daily, [rules, statehood](GameState& s, Rng&) { (void)heraldry_update(s, *rules, statehood.get()); });
}

// --- queries ----------------------------------------------------------------------------------------------------------
const HeraldicIdentity* heraldic_identity(const GameState& s, const std::string& tag) {
    const auto i = s.heraldry.of_state.find(tag);
    if (i == s.heraldry.of_state.end()) return nullptr;
    const auto id = s.heraldry.identities.find(i->second);
    return id == s.heraldry.identities.end() ? nullptr : &id->second;
}

const HeraldicVersion* current_heraldry(const GameState& s, const std::string& tag) {
    const HeraldicIdentity* id = heraldic_identity(s, tag);
    if (!id || id->versions.empty()) return nullptr;
    const auto v = s.heraldry.versions.find(id->versions.back());
    return v == s.heraldry.versions.end() ? nullptr : &v->second;
}

std::vector<const HeraldicVersion*> heraldic_history(const GameState& s, const std::string& tag) {
    std::vector<const HeraldicVersion*> out;
    if (const HeraldicIdentity* id = heraldic_identity(s, tag))
        for (const std::uint64_t v : id->versions)
            if (const auto it = s.heraldry.versions.find(v); it != s.heraldry.versions.end()) out.push_back(&it->second);
    return out;
}

std::vector<const DynasticTenure*> dynastic_history(const GameState& s, const std::string& tag) {
    std::vector<const DynasticTenure*> out;
    for (const DynasticTenure& t : s.heraldry.tenures)
        if (t.state == tag) out.push_back(&t);
    return out;
}

std::optional<heraldry::Composition> composition_of(const HeraldicVersion& v) {
    if (v.composition.empty()) return std::nullopt;
    return heraldry::Composition::from_key(v.composition);
}

std::vector<std::pair<std::string, std::string>> similar_identities(const GameState& s, double threshold) {
    std::vector<std::pair<std::string, std::string>> out;
    const auto all = active_compositions(s, "");
    for (std::size_t i = 0; i < all.size(); ++i)
        for (std::size_t j = i + 1; j < all.size(); ++j)
            if (heraldry::similarity(all[i].second, all[j].second) >= threshold) out.emplace_back(all[i].first, all[j].first);
    return out;
}

std::uint64_t heraldry_digest(const GameState& s) {
    std::ostringstream o;
    const HeraldryState& h = s.heraldry;
    o << h.next_identity << '/' << h.next_version << '/' << h.last_event << ';';
    for (const auto& [id, v] : h.versions)
        o << id << ',' << v.identity << ',' << v.state << ',' << v.adopted << ',' << v.closed << ',' << v.ended << ',' << v.provenance << ',' << v.asset << ',' << v.composition << ','
          << v.flag << ',' << v.ornament << ',' << v.change << ',' << v.previous << ',' << v.next << ',' << v.restored_from << ';';
    for (const auto& [tag, id] : h.of_state) o << tag << '=' << id << ';';
    for (const auto& [d, a] : h.houses) o << d << ',' << a.composition << ',' << a.asset << ',' << a.extinct << ';';
    for (const DynasticTenure& t : h.tenures) o << t.state << ',' << t.dynasty << ',' << t.from << ',' << t.to << ';';
    for (const auto& [m, x] : h.movements) o << m << ',' << x.composition << ';';
    return heraldry::hash_text(o.str());
}

std::string provenance_label(const std::string& p) {
    if (p == "historical") return "storico documentato (immagine di un documento d'epoca)";
    if (p == "reconstruction") return "ricostruzione storica (disegno moderno da fonti)";
    if (p == "original") return "originale AETERNUM (non storico)";
    if (p == "generated") return "immagine generata con AI da una blasonatura documentata (non verificata)";
    if (p == "provisional") return "provvisorio";
    if (p == "derived") return "derivato da un predecessore (originale AETERNUM)";
    if (p == "restored") return "ripristinato da una versione precedente";
    return "provenienza non determinata";
}

std::string change_label(const std::string& c) {
    if (c == "initial") return "in uso all'inizio";
    if (c == "founding") return "fondazione dello Stato";
    if (c == "provisional_end") return "identità definitiva dopo quella provvisoria";
    if (c == "dynastic") return "cambio dinastico";
    if (c == "institutional_variant") return "variante istituzionale";
    if (c == "new_emblem") return "nuovo emblema nazionale";
    if (c == "restoration") return "restaurazione";
    if (c == "unification") return "unificazione";
    return c;
}

std::string version_code(std::uint64_t id) { return "H" + std::to_string(id); }

}  // namespace aeternum::sim

#include "sim/statehood.hpp"

#include <algorithm>
#include <fstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "sim/political_events.hpp"

namespace aeternum::sim {

namespace {

using json = nlohmann::json;

std::vector<std::string> strings(const json& j, const char* key) {
    std::vector<std::string> out;
    if (j.contains(key))
        for (const json& v : j.at(key)) out.push_back(v.get<std::string>());
    return out;
}

world::Nation* nation_mut(GameState& s, const std::string& tag) {
    for (world::Nation& n : s.campaign.nations)
        if (n.tag == tag) return &n;
    return nullptr;
}

std::string family_of(const StatehoodRules& r, const std::string& regime) {
    const RegimeInfo* i = r.regime(regime);
    return i ? i->family : std::string("other");
}

// The claim of the reigning house, from the rules (documented | generated | lawful | crisis | elected | usurper). A
// lawful heir keeps what the house had; a court never set takes what its ruler is.
int claim_value(const GameState& s, const StatehoodRules& r, const std::string& tag) {
    const auto c = s.courts.find(tag);
    if (c == s.courts.end()) return -1;
    if (c->second.dynastic_legitimacy >= 0) return c->second.dynastic_legitimacy;
    std::string claim = c->second.claim;
    if (claim.empty() || claim == "lawful") {
        const auto ruler = s.characters.find(c->second.ruler);
        claim = ruler != s.characters.end() && ruler->second.historical ? "documented" : "generated";
    }
    const auto v = r.dynastic_legitimacy.find(claim);
    return v == r.dynastic_legitimacy.end() ? -1 : v->second;
}

void clamp_stability(GameState& s, const std::string& tag, std::int64_t delta) {
    if (auto c = s.countries.find(tag); c != s.countries.end()) c->second.stability = std::clamp<std::int64_t>(c->second.stability + delta, -3000, 3000);
}

}  // namespace

const RegimeInfo* StatehoodRules::regime(const std::string& id) const {
    const auto it = regimes.find(id);
    return it == regimes.end() ? nullptr : &it->second;
}
const TransitionRule* StatehoodRules::transition(const std::string& id) const {
    for (const TransitionRule& t : transitions)
        if (t.id == id) return &t;
    return nullptr;
}
const Ideology* StatehoodRules::ideology(const std::string& id) const {
    for (const Ideology& i : ideologies)
        if (i.id == id) return &i;
    return nullptr;
}

std::optional<StatehoodRules> load_statehood_rules(const std::filesystem::path& file, const PoliticsRules* politics, geo::IssueLog& log) {
    std::ifstream in(file);
    if (!in) {
        log.error("statehood.missing", file.generic_string() + ": file mancante");
        return std::nullopt;
    }
    try {
        const json j = json::parse(in);
        StatehoodRules r;
        for (const auto& [id, rj] : j.at("regimes").items()) {
            RegimeInfo i;
            i.id = id;
            i.family = rj.at("family");
            if (i.family != "monarchy" && i.family != "republic" && i.family != "other") throw std::runtime_error("regime " + id + ": famiglia " + i.family + " sconosciuta");
            i.label = rj.at("label");
            i.legitimation = rj.at("legitimation");
            i.succession = rj.at("succession");
            i.law = rj.value("law", "");
            i.limits = strings(rj, "limits");
            i.documented_1444 = rj.value("documented_1444", false);
            r.regimes[id] = i;
        }
        for (const auto& [family, tj] : j.at("titles").items())
            if (!family.starts_with("$")) r.titles[family] = {tj.at("title"), tj.at("pattern")};
        r.short_prefixes = strings(j.at("short_name_patterns"), "prefixes");
        for (const json& tj : j.at("transitions")) {
            TransitionRule t;
            t.id = tj.at("id");
            t.from = strings(tj, "from");
            t.to = tj.at("to");
            t.kind = tj.at("kind");
            t.label = tj.at("label");
            const json& q = tj.at("requires");
            t.min_legitimacy = q.value("min_legitimacy", -1);
            t.max_legitimacy = q.value("max_legitimacy", -1);
            t.min_centralization = q.value("min_centralization", -1001);
            t.min_army_loyalty = q.value("min_army_loyalty", -1);
            t.min_stability = q.value("min_stability", std::int64_t{-1000000});
            t.crisis_min = q.value("crisis_min", 0);
            t.from_year = q.value("from_year", 0);
            t.no_crisis = q.value("no_crisis", false);
            const json c = tj.value("cost", json::object());
            t.cost_stability = c.value("stability", std::int64_t{0});
            t.cost_legitimacy = c.value("legitimacy", 0);
            t.dynasty = tj.value("dynasty", "keep");
            t.rename = tj.value("rename", false);
            t.action = tj.value("action", false);
            if (t.dynasty != "keep" && t.dynasty != "deposed" && t.dynasty != "new_head") throw std::runtime_error("transizione " + t.id + ": dinastia " + t.dynasty + " sconosciuta");
            if (!r.regimes.count(t.to)) throw std::runtime_error("transizione " + t.id + ": regime " + t.to + " non classificato");
            for (const std::string& f : t.from)
                if (f != "*" && !r.regimes.count(f)) throw std::runtime_error("transizione " + t.id + ": regime di partenza " + f + " non classificato");
            if (r.transition(t.id)) throw std::runtime_error("transizione " + t.id + " ripetuta");
            r.transitions.push_back(t);
        }
        for (const json& ij : j.at("ideologies")) {
            Ideology i;
            i.id = ij.at("id");
            i.name = ij.at("name");
            i.from_year = ij.at("from_year");
            i.families = strings(ij, "families");
            i.reference = ij.value("reference", "");
            r.ideologies.push_back(i);
        }
        for (const auto& [k, v] : j.at("default_ideology").items()) {
            r.default_ideology[k] = v.get<std::string>();
            if (!r.ideology(r.default_ideology[k])) throw std::runtime_error("ideologia predefinita " + r.default_ideology[k] + " inesistente");
        }
        for (const auto& [k, v] : j.at("dynastic_legitimacy").items())
            if (!k.starts_with("$")) r.dynastic_legitimacy[k] = std::clamp(v.get<int>(), 0, 1000);
        // Every regime of the politics rules is classified, and every classified regime exists there.
        if (politics) {
            for (const auto& [id, g] : politics->regimes)
                if (!r.regimes.count(id)) throw std::runtime_error("regime " + id + " di politics.json non classificato in statehood.json");
            for (const auto& [id, i] : r.regimes)
                if (!politics->regime(id)) throw std::runtime_error("regime " + id + " classificato ma assente da politics.json");
        }
        return r;
    } catch (const std::exception& e) {
        log.error("statehood.invalid", file.generic_string() + ": " + e.what());
        return std::nullopt;
    }
}

std::string derive_short_name(const StatehoodRules& r, const std::string& official) {
    for (const std::string& p : r.short_prefixes)
        if (official.size() > p.size() && official.starts_with(p)) {
            std::string rest = official.substr(p.size());
            // "Regno di Bosnia (Tvrtko)": the qualifier in brackets is not part of the name.
            if (const auto b = rest.find(" ("); b != std::string::npos) rest = rest.substr(0, b);
            return rest;
        }
    return "";
}

void build_identities(GameState& s, const StatehoodRules& r) {
    for (const world::Nation& n : s.campaign.nations) {
        if (s.identities.count(n.tag)) continue;
        StateIdentity& id = s.identities[n.tag];
        id.short_name = derive_short_name(r, n.name);
        id.short_derived = !id.short_name.empty();
        if (id.short_derived)
            for (const auto& p : r.short_prefixes)
                if (n.name.starts_with(p)) {
                    std::string t = p.substr(0, p.find(' '));
                    if (!t.empty()) t[0] = static_cast<char>(t[0] - 'A' + 'a');  // "Regno" -> "regno": ASCII initials only
                    id.title = t;
                    break;
                }
        id.names.push_back({0, n.name, id.short_name, id.title, "nome dello scenario"});
        id.symbol = n.entity_id;
        const auto p = s.polities.find(n.tag);
        const std::string regime = p == s.polities.end() ? std::string() : p->second.regime;
        const std::string family = family_of(r, regime);
        const auto by_regime = r.default_ideology.find(regime);
        id.ideology = by_regime != r.default_ideology.end() ? by_regime->second : r.default_ideology.count(family) ? r.default_ideology.at(family) : std::string("custom");
        id.ideology_since = 0;
        if (id.government == 0) {
            id.government = s.next_government_id++;
            id.government_since = 0;
            id.government_cause = "governo in carica all'inizio dello scenario";
        }
    }
    // The claims of the courts are not written here: -1 is read from the rules when asked (dynastic_legitimacy_of), the
    // same in a game run on and in one loaded from a save.
}

int dynastic_legitimacy_of(const GameState& s, const StatehoodRules& r, const std::string& tag) { return claim_value(s, r, tag); }

void install_statehood(Simulation& simulation, std::shared_ptr<const StatehoodRules> rules) {
    build_identities(simulation.state(), *rules);
}

const StateIdentity* identity_of(const GameState& s, const std::string& tag) {
    const auto it = s.identities.find(tag);
    return it == s.identities.end() ? nullptr : &it->second;
}

std::string existence(const GameState& s, const std::string& tag) {
    if (const StateIdentity* id = identity_of(s, tag); id && id->dissolved != 0) return "dissolved";
    for (const auto& [province, p] : s.campaign.provinces)
        if (p.owner == tag) return "exists";
    // ED-3.3: a state that lost its land in play and still has a living ruler is in exile, not dissolved.
    if (const StateIdentity* id = identity_of(s, tag); id && id->landless_since != 0)
        if (const auto c = s.courts.find(tag); c != s.courts.end())
            if (const auto ch = s.characters.find(c->second.ruler); ch != s.characters.end() && ch->second.alive()) return "exile";
    return "without_territory";
}

const RegimeInfo* regime_info_of(const GameState& s, const StatehoodRules& r, const std::string& tag) {
    const auto p = s.polities.find(tag);
    return p == s.polities.end() ? nullptr : r.regime(p->second.regime);
}

std::string succession_method(const GameState& s, const StatehoodRules& r, const std::string& tag) {
    if (s.contests.count(tag)) return "contested";
    const RegimeInfo* i = regime_info_of(s, r, tag);
    const auto c = s.courts.find(tag);
    if (c != s.courts.end() && c->second.ruler != 0) {
        if (c->second.law == "male_preference") return "primogeniture";
        if (c->second.law == "agnatic" || c->second.law == "elective" || c->second.law == "designated") return c->second.law;
    }
    return i ? i->succession : std::string("collective");
}

std::vector<TransitionOption> transitions_for(const GameState& s, const StatehoodRules& r, const std::string& tag) {
    std::vector<TransitionOption> out;
    const auto pit = s.polities.find(tag);
    if (pit == s.polities.end()) return out;
    const Polity& p = pit->second;
    const int year = s.date().year;
    const auto cit = s.countries.find(tag);
    const std::int64_t stability = cit == s.countries.end() ? 0 : cit->second.stability;
    for (const TransitionRule& t : r.transitions) {
        const bool from = std::find(t.from.begin(), t.from.end(), p.regime) != t.from.end() || std::find(t.from.begin(), t.from.end(), "*") != t.from.end();
        if (!from || t.to == p.regime) continue;
        TransitionOption o{&t, true, ""};
        const auto no = [&](std::string why) {
            if (o.allowed) o.reason = std::move(why);
            o.allowed = false;
        };
        if (s.identities.count(tag) && s.identities.at(tag).dissolved) no("lo Stato non esiste più");
        if (year < t.from_year) no("non prima del " + std::to_string(t.from_year));
        if (t.min_legitimacy >= 0 && p.legitimacy < t.min_legitimacy) no("legittimità del regime sotto " + std::to_string(t.min_legitimacy / 10) + "%");
        if (t.max_legitimacy >= 0 && p.legitimacy > t.max_legitimacy) no("il regime è ancora legittimo (" + std::to_string(p.legitimacy / 10) + "%)");
        if (p.centralization < t.min_centralization) no("accentramento insufficiente");
        if (t.min_army_loyalty >= 0 && p.army_loyalty < t.min_army_loyalty) no("l'esercito non è abbastanza fedele a chi lo guida");
        if (stability < t.min_stability) no("stabilità troppo bassa");
        if (t.no_crisis && (p.crisis.level > 0 || p.revolution.active)) no("non durante una crisi politica");
        if (p.crisis.level < t.crisis_min && !(t.crisis_min > 0 && p.revolution.active)) no("serve una crisi politica di livello " + std::to_string(t.crisis_min) + " o più");
        out.push_back(o);
    }
    return out;
}

ActionResult can_transition(const GameState& s, const StatehoodRules& r, const std::string& tag, const std::string& id) {
    if (!r.transition(id)) return {false, "cambio di regime sconosciuto"};
    for (const TransitionOption& o : transitions_for(s, r, tag))
        if (o.rule->id == id) return {o.allowed, o.reason};
    return {false, "non previsto dal regime attuale"};
}

std::vector<const Ideology*> available_ideologies(const StatehoodRules& r, int year, const std::string& family) {
    std::vector<const Ideology*> out;
    for (const Ideology& i : r.ideologies)
        if (year >= i.from_year && std::find(i.families.begin(), i.families.end(), family) != i.families.end()) out.push_back(&i);
    return out;
}

ActionResult rename_state(GameState& s, const std::string& tag, const std::string& official, const std::string& short_name, const std::string& title, const std::string& cause) {
    world::Nation* n = nation_mut(s, tag);
    if (!n) return {false, "Stato sconosciuto"};
    if (official.empty()) return {false, "nome vuoto"};
    StateIdentity& id = s.identities[tag];
    if (official == n->name && (short_name.empty() || short_name == id.short_name) && (title.empty() || title == id.title)) return {false, "il nome è già questo"};
    const std::string before = n->name;
    n->name = official;
    if (!short_name.empty()) {
        id.short_name = short_name;
        id.short_derived = false;
    }
    if (!title.empty()) id.title = title;
    id.names.push_back({s.today, official, id.short_name, id.title, cause});
    s.changes.heads = true;  // the interface reads names again
    PoliticalEvent e;
    e.state = tag;
    e.kind = "rename";
    e.name_before = before;
    e.name_after = official;
    e.government_before = e.government_after = id.government;
    e.cause = cause;
    e.consequences = {"stesso Stato, stesso identificativo (" + tag + ")"};
    record_political_event(s, std::move(e));
    s.log.push_back({s.today, "rename", tag, before + " prende il nome di " + official + " (" + cause + ")"});
    return {true, ""};
}

ActionResult set_ideology(GameState& s, const StatehoodRules& r, const std::string& tag, const std::string& ideology, const std::string& cause) {
    const Ideology* i = r.ideology(ideology);
    if (!i) return {false, "orientamento sconosciuto"};
    if (s.date().year < i->from_year) return {false, i->name + ": non disponibile prima del " + std::to_string(i->from_year)};
    const std::string family = family_of(r, s.polities.count(tag) ? s.polities.at(tag).regime : std::string());
    if (std::find(i->families.begin(), i->families.end(), family) == i->families.end()) return {false, i->name + ": incompatibile con la forma di governo"};
    StateIdentity& id = s.identities[tag];
    if (id.ideology == ideology) return {false, "è già l'orientamento del governo"};
    PoliticalEvent e;
    e.state = tag;
    e.kind = "ideology";
    e.ideology_before = id.ideology;
    e.ideology_after = ideology;
    e.government_before = e.government_after = id.government;
    e.cause = cause;
    id.ideology = ideology;
    id.ideology_since = s.today;
    record_political_event(s, std::move(e));
    return {true, ""};
}

ActionResult designate_heir(GameState& s, const std::string& tag, std::uint64_t character) {
    const auto c = s.courts.find(tag);
    if (c == s.courts.end() || c->second.ruler == 0) return {false, "nessun sovrano"};
    if (c->second.law != "designated") return {false, "la legge di successione non prevede la designazione"};
    const auto who = s.characters.find(character);
    if (who == s.characters.end() || !who->second.alive() || who->second.nation != tag || character == c->second.ruler) return {false, "erede non valido"};
    c->second.heir = character;
    s.log.push_back({s.today, "succession_law", tag, who->second.name + " designato erede"});
    return {true, ""};
}

ActionResult set_succession_law(GameState& s, const std::string& tag, const std::string& law, const std::string& cause) {
    const auto c = s.courts.find(tag);
    if (c == s.courts.end() || c->second.ruler == 0) return {false, "nessun trono ereditario"};
    if (law != "male_preference" && law != "agnatic" && law != "designated") return {false, "legge sconosciuta"};
    if (c->second.law == "elective") return {false, "una corona elettiva cambia legge solo con un cambio di regime"};
    if (c->second.law == law) return {false, "è già la legge in vigore"};
    PoliticalEvent e;
    e.state = tag;
    e.kind = "institution";
    e.government_before = e.government_after = s.identities[tag].government;
    e.cause = cause;
    e.consequences = {"legge di successione: " + c->second.law + " -> " + law};
    c->second.law = law;
    record_political_event(s, std::move(e));
    return {true, ""};
}

ActionResult apply_transition(GameState& s, const StatehoodRules& r, const PoliticsRules& politics, const DynastyRules& dynasty, const std::string& tag,
                              const std::string& transition_id, const std::string& cause) {
    if (const ActionResult ok = can_transition(s, r, tag, transition_id); !ok.ok) return ok;
    const TransitionRule& t = *r.transition(transition_id);
    const RegimeInfo& to = *r.regime(t.to);
    Polity& before = s.polities.at(tag);
    const std::string family_before = family_of(r, before.regime);
    // The head, by the rule: a new head of the strongest faction, or none (a collective government); before the
    // institutions are rebuilt, so that the regime's event follows the head's.
    if (t.dynasty == "deposed" || t.dynasty == "new_head") {
        std::uint64_t leader = 0;
        int best = -1;
        for (const Faction& f : before.factions) {
            const int weight = t.to == "military_government" ? f.army_influence : f.power;
            if (f.leader != 0 && s.characters.count(f.leader) && s.characters.at(f.leader).alive() && weight > best) {
                best = weight;
                leader = f.leader;
            }
        }
        const bool collective = to.family != "monarchy" && t.to != "military_government";
        install_head(s, tag, collective ? 0 : leader, collective ? to.label : (to.family == "monarchy" ? "re" : "capo del governo militare"), collective);
        if (auto c = s.courts.find(tag); c != s.courts.end()) c->second.claim = "usurper";
    }
    change_regime(s, politics, dynasty, tag, t.to, cause);
    if (t.kind == "institution" && !s.political_events.empty() && s.political_events.back().kind == "regime") s.political_events.back().kind = "institution";
    if (!s.political_events.empty()) s.political_events.back().consequences.push_back("transizione: " + t.label);
    // The law of the throne the new regime asks for (an elective crown).
    if (auto c = s.courts.find(tag); c != s.courts.end() && !to.law.empty() && c->second.ruler != 0) c->second.law = to.law;
    // Costs, after the institutions (change_regime sets the regime's legitimacy).
    clamp_stability(s, tag, t.cost_stability);
    Polity& after = s.polities.at(tag);
    after.legitimacy = std::clamp(after.legitimacy + t.cost_legitimacy, 0, 1000);
    if (auto c = s.courts.find(tag); c != s.courts.end()) c->second.dynastic_legitimacy = claim_value(s, r, tag);
    // The orientation, if the new family excludes it.
    StateIdentity& id = s.identities[tag];
    if (const Ideology* i = r.ideology(id.ideology); i && std::find(i->families.begin(), i->families.end(), to.family) == i->families.end()) {
        const auto d = r.default_ideology.count(t.to) ? r.default_ideology.at(t.to) : r.default_ideology.count(to.family) ? r.default_ideology.at(to.family) : std::string("custom");
        set_ideology(s, r, tag, d, "il nuovo regime non ammette l'orientamento precedente");
    }
    // The name, if the rule renames, the family changes and the short name is known: never invented.
    if (t.rename && to.family != family_before && !id.short_name.empty()) {
        const auto title = r.titles.find(to.family);
        if (title != r.titles.end() && !title->second.second.empty()) {
            std::string name = title->second.second;
            name.replace(name.find("{short}"), 7, id.short_name);
            rename_state(s, tag, name, "", title->second.first, "nuovo regime: " + to.label);
        }
    }
    s.log.push_back({s.today, "regime_change", tag, t.label + ": " + to.label + " (" + cause + ")"});
    return {true, ""};
}

}  // namespace aeternum::sim

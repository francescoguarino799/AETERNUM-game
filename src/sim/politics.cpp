#include "sim/politics.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <numeric>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/currency.hpp"
#include "sim/electoral.hpp"
#include "sim/political_events.hpp"
#include "sim/random.hpp"

namespace aeternum::sim {

using json = nlohmann::json;

namespace {

constexpr double kYear = 365.2425;
constexpr std::size_t kHistory = 40;   // political events kept per state
constexpr std::size_t kOffices = 12;   // offices kept per family
constexpr int kMaxFamilyMembers = 4;   // living members a family grows to by births

// --- rules ------------------------------------------------------------------------------------

std::vector<std::string> strings(const json& j, const char* key) {
    std::vector<std::string> out;
    if (j.contains(key))
        for (const json& v : j.at(key)) out.push_back(v.get<std::string>());
    return out;
}

// --- helpers ----------------------------------------------------------------------------------

int year_of(const GameState& s) { return from_serial(s.today).year; }
int age_of_c(const GameState& s, const Character& c) { return std::max(0, static_cast<int>((s.today - c.birth) / kYear)); }

Rng stream(const GameState& s, const std::string& tag, const std::string& key) { return Rng::stream(s.seed, "politics:" + tag + ":" + key, s.today); }

void note(GameState& s, Polity& p, const std::string& kind, const std::string& text) {
    p.history.push_back(format_iso(s.date()) + " " + text);
    if (p.history.size() > kHistory) p.history.erase(p.history.begin());
    // Crises, uprisings, coups and changes of regime are news everywhere; the life of the
    // families and the routine of the councils only for the state played.
    if (kind != "politics" || p.tag == s.player) s.log.push_back({s.today, kind, p.tag, text});
}

std::string nation_name(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

bool at_war_any(const GameState& s, const std::string& tag) {
    return std::any_of(s.campaign.relations.begin(), s.campaign.relations.end(), [&](const world::Relation& r) { return r.type == "war" && (r.a == tag || r.b == tag); });
}

Faction* faction_mut(Polity& p, const std::string& id) {
    for (Faction& f : p.factions)
        if (f.id == id) return &f;
    return nullptr;
}

bool alive_free(const GameState& s, std::uint64_t id) {
    const auto c = s.characters.find(id);
    if (c == s.characters.end() || !c->second.alive()) return false;
    const auto pp = s.political.find(id);
    return pp == s.political.end() || !pp->second.exiled;
}

std::string replace_all(std::string s, const std::string& key, const std::string& value) {
    for (std::size_t at = s.find(key); at != std::string::npos; at = s.find(key, at + value.size())) s.replace(at, key.size(), value);
    return s;
}

std::string squeeze(std::string s) {
    std::string out;
    for (const char ch : s)
        if (!(ch == ' ' && (out.empty() || out.back() == ' '))) out += ch;
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// --- names ------------------------------------------------------------------------------------

// The naming rules of a state's political class: the tradition of data/rules/
// political_names.json for its tag or culture, otherwise the culture's own
// tradition of data/rules/names.json (given names, and its houses as surnames).
NameRules name_rules_of(const GameState& s, const PoliticsRules& r, const DynastyRules& d, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    if (const auto it = r.name_by_tag.find(tag); it != r.name_by_tag.end())
        if (const auto nr = r.names.find(it->second); nr != r.names.end()) return nr->second;
    if (n) {
        const NameTradition& t = d.tradition_of(*n);
        if (const auto it = r.name_by_culture.find(t.id); it != r.name_by_culture.end())
            if (const auto nr = r.names.find(it->second); nr != r.names.end()) return nr->second;
        NameRules out;
        out.id = "dynasty:" + t.id;
        out.pattern = t.pattern.empty() ? "{given} {surname}" : replace_all(t.pattern, "{house}", "{surname}");
        out.male = t.male;
        out.female = t.female;
        out.noble = t.houses;
        out.common = t.houses;
        return out;
    }
    return r.names.begin()->second;
}

bool noble_rank(const std::string& rank) { return rank == "noble" || rank == "patrician" || rank == "ministerial" || rank == "military" || rank == "tribal"; }

// Words of the documented rulers' names: a generated family never takes them.
std::set<std::string> ruler_words(const GameState& s) {
    std::set<std::string> out;
    for (const world::Nation& n : s.campaign.nations) {
        if (n.head.empty() || n.head.status == "generated") continue;
        std::string w;
        for (const char ch : n.head.name + " ") {
            if (ch == ' ' || ch == '\'' || ch == '(' || ch == ')' || ch == ',') {
                if (w.size() >= 5) out.insert(w);
                w.clear();
            } else {
                w += ch;
            }
        }
    }
    return out;
}

bool clashes_with_rulers(const std::string& surname, const std::set<std::string>& words) {
    std::string w;
    for (const char ch : surname + " ") {
        if (ch == ' ' || ch == '\'') {
            if (w.size() >= 5 && words.count(w)) return true;
            w.clear();
        } else {
            w += ch;
        }
    }
    return false;
}

const std::string& pick(const std::vector<std::string>& v, Rng& rng) {
    static const std::string none = "?";
    return v.empty() ? none : v[static_cast<std::size_t>(rng.range(0, static_cast<int>(v.size()) - 1))];
}

// A patronymic from the father's name; the Russian rule softens -ij and -ej
// (Jurij -> Jur'evič, Andrej -> Andreevič) instead of adding -ovič blindly.
std::string patronymic(const NameRules& n, const std::string& father) {
    if (n.patronymic.empty()) return father;
    if (n.patronymic == "{father}ovič" && father.size() > 2) {
        const std::string end = father.substr(father.size() - 2);
        if (end == "ij") return father.substr(0, father.size() - 2) + "'evič";
        if (end == "ej") return father.substr(0, father.size() - 1) + "evič";
    }
    return replace_all(n.patronymic, "{father}", father);
}

std::string honorific_for_rank(const NameRules& n, const std::string& rank) {
    const std::string key = rank == "clerical" ? "efendi" : (rank == "ministerial" || rank == "burgher") ? "agha" : "bey";
    const auto it = n.honorifics.find(key);
    if (it != n.honorifics.end()) return it->second;
    const auto any = n.honorifics.find("");
    return any == n.honorifics.end() ? std::string() : any->second;
}

std::string compose(const NameRules& n, const std::string& pattern, const std::string& given, const std::string& surname, const std::string& father, const std::string& title) {
    std::string out = pattern;
    out = replace_all(out, "{given}", given);
    out = replace_all(out, "{surname}", surname);
    out = replace_all(out, "{patronymic}", patronymic(n, father));
    out = replace_all(out, "{father}", father);
    out = replace_all(out, "{title}", title);
    return squeeze(out);
}

// --- context ----------------------------------------------------------------------------------

// Families and people of each state, built in one pass over the world (the monthly
// and yearly systems build it once for every state).
struct PolityIndex {
    std::vector<std::string> fams;
    std::vector<std::uint64_t> people;
};
std::map<std::string, PolityIndex> index_all(const GameState& s) {
    std::map<std::string, PolityIndex> out;
    for (const auto& [id, f] : s.families)
        if (!f.extinct) out[f.polity].fams.push_back(id);
    for (const auto& [id, pp] : s.political)
        if (alive_free(s, id)) out[pp.polity].people.push_back(id);
    return out;
}

// One state's politics being updated, with an index of its families and people
// (the world has thousands of characters, a state a few dozen).
struct Ctx {
    GameState& s;
    const PoliticsRules& r;
    const DynastyRules& d;
    Polity& p;
    const RegimeRule& reg;
    NameRules names;
    std::vector<std::string> fams;                              // families of the state
    std::map<std::string, std::vector<std::uint64_t>> members;  // by family: people with a political profile
    std::vector<std::uint64_t> people;                          // everyone with a political profile here
    Ctx(GameState& state, const PoliticsRules& rules, const DynastyRules& dynasty, Polity& polity, const RegimeRule& regime, const PolityIndex* index = nullptr)
        : s(state), r(rules), d(dynasty), p(polity), reg(regime), names(name_rules_of(state, rules, dynasty, polity.tag)) {
        if (index) {
            fams = index->fams;
            people = index->people;
        } else {
            for (const auto& [id, f] : s.families)
                if (f.polity == p.tag) fams.push_back(id);
            for (const auto& [id, pp] : s.political)
                if (pp.polity == p.tag) people.push_back(id);
        }
        for (const std::uint64_t id : people)
            if (const auto c = s.characters.find(id); c != s.characters.end()) members[c->second.dynasty].push_back(id);
    }
};

std::vector<std::string> families_of(const Ctx& x, const std::string& faction) {
    std::vector<std::string> out;
    for (const std::string& id : x.fams) {
        const PoliticalFamily& f = x.s.families.at(id);
        if (f.faction == faction && !f.extinct && !f.exiled) out.push_back(id);
    }
    return out;
}

// Outside an update (rare): the same from the whole world.
std::vector<std::string> families_of_state(const GameState& s, const Polity& p, const std::string& faction) {
    std::vector<std::string> out;
    for (const auto& [id, f] : s.families)
        if (f.polity == p.tag && f.faction == faction && !f.extinct && !f.exiled) out.push_back(id);
    return out;
}

std::vector<std::uint64_t> members_of_family(const Ctx& x, const std::string& family) {
    std::vector<std::uint64_t> out;
    if (const auto it = x.members.find(family); it != x.members.end())
        for (const std::uint64_t id : it->second)
            if (alive_free(x.s, id)) out.push_back(id);
    return out;
}

std::set<std::uint64_t> seated(const Polity& p) {
    std::set<std::uint64_t> out;
    for (const PoliticalBody& b : p.bodies)
        for (const Seat& seat : b.seats)
            if (seat.holder != 0) out.insert(seat.holder);
    return out;
}

std::vector<std::string> pick_traits(const DynastyRules& d, Rng& rng) {
    std::vector<std::string> out;
    for (int guard = 0; static_cast<int>(out.size()) < 2 && guard < 40 && !d.traits.empty(); ++guard) {
        const Trait& t = d.traits[static_cast<std::size_t>(rng.range(0, static_cast<int>(d.traits.size()) - 1))];
        const bool clash = std::any_of(out.begin(), out.end(), [&](const std::string& o) { return o == t.id || o == t.opposite || d.trait(o)->opposite == t.id; });
        if (!clash) out.push_back(t.id);
    }
    return out;
}

bool has_trait(const Character& c, const char* t) { return std::find(c.traits.begin(), c.traits.end(), t) != c.traits.end(); }

// A new person of a family: name by the tradition, unique among the living of the
// state; temper, skills and interests of a member of that faction.
std::uint64_t make_person(Ctx& x, const std::string& family, char sex, int age, std::uint64_t father, Rng& rng) {
    const PoliticalFamily& fam = x.s.families.at(family);
    const Dynasty& dyn = x.s.dynasties.at(family);
    std::set<std::string> used;
    for (const std::uint64_t pid : x.people)
        if (const auto pc = x.s.characters.find(pid); pc != x.s.characters.end() && pc->second.alive()) used.insert(pc->second.name);
    if (const auto court = x.s.courts.find(x.p.tag); court != x.s.courts.end())
        for (const std::uint64_t cid : {court->second.ruler, court->second.heir})
            if (const auto cc = x.s.characters.find(cid); cc != x.s.characters.end()) used.insert(cc->second.name);
    const auto fit = x.s.characters.find(father);
    Character c;
    c.nation = x.p.tag;
    c.sex = sex;
    c.dynasty = family;
    c.father = father;
    c.historical = false;
    c.note = "personaggio generato dalla politica: non storico";
    const std::string title = honorific_for_rank(x.names, fam.rank);
    std::string name;
    for (int attempt = 0; attempt < 14; ++attempt) {
        const std::string given = pick(sex == 'f' ? x.names.female : x.names.male, rng);
        const std::string father_given = fit != x.s.characters.end() ? fit->second.given : pick(x.names.male, rng);
        name = compose(x.names, attempt < 10 ? x.names.pattern : (x.names.unique.empty() ? "{given} {surname}, figlio di {father}" : x.names.unique), given,
                       dyn.name, father_given, title);
        if (sex == 'f' && attempt >= 10) name = replace_all(name, "figlio di", "figlia di");
        c.given = given;
        if (!used.count(name)) break;
    }
    // Still the same as someone alive: told apart by the father's name, as the sources do.
    if (used.count(name)) name += " di " + (fit != x.s.characters.end() ? fit->second.given : pick(x.names.male, rng)) + " (" + std::to_string(x.s.next_character_id) + ")";
    c.name = name;
    c.birth = x.s.today - static_cast<int>(kYear * age) - rng.range(0, 364);
    c.birth_estimated = false;
    c.traits = pick_traits(x.d, rng);
    c.id = x.s.next_character_id++;
    const std::uint64_t id = c.id;
    x.s.characters[id] = c;
    PoliticalProfile pp;
    pp.polity = x.p.tag;
    pp.faction = fam.faction;
    pp.ambition = rng.range(10, 90);
    pp.loyalty = std::clamp(fam.loyalty / 10 + rng.range(-20, 20), 0, 100);
    if (has_trait(c, "leale")) pp.loyalty = std::min(100, pp.loyalty + 20);
    if (has_trait(c, "opportunista")) pp.loyalty = std::max(0, pp.loyalty - 20);
    if (has_trait(c, "ambizioso")) pp.ambition = std::min(100, pp.ambition + 20);
    if (has_trait(c, "prudente")) pp.ambition = std::max(0, pp.ambition - 15);
    pp.administration = rng.range(2, 14) + (fam.rank == "ministerial" || fam.rank == "clerical" ? 4 : 0);
    pp.diplomacy = rng.range(2, 14) + (has_trait(c, "diplomatico") ? 4 : 0) + (fam.rank == "patrician" ? 2 : 0);
    pp.military = rng.range(2, 14) + (fam.rank == "military" || fam.rank == "tribal" ? 5 : 0);
    pp.prestige = std::clamp(fam.prestige / 2 + rng.range(0, 200), 0, 1000);
    if (const FactionRule* fr = x.reg.faction(fam.faction)) pp.interests = fr->interests;
    if (!x.r.interests.empty()) {
        auto it = x.r.interests.begin();
        std::advance(it, rng.range(0, static_cast<int>(x.r.interests.size()) - 1));
        if (std::find(pp.interests.begin(), pp.interests.end(), it->first) == pp.interests.end()) pp.interests.push_back(it->first);
    }
    x.s.political[id] = pp;
    x.members[family].push_back(id);
    x.people.push_back(id);
    return id;
}

// A new family of a faction: its name from the tradition, unique in the state and
// never a documented ruler's.
std::string make_family(Ctx& x, const std::string& faction, const std::string& rank, Rng& rng, bool emerging) {
    std::set<std::string> taken;
    for (const auto& [id, f] : x.s.families)
        if (f.polity == x.p.tag) taken.insert(x.s.dynasties.at(id).name);
    const std::set<std::string> words = ruler_words(x.s);
    const std::vector<std::string>& pool = noble_rank(rank) ? x.names.noble : x.names.common;
    std::string name;
    for (int attempt = 0; attempt < 30; ++attempt) {
        name = pick(pool.empty() ? x.names.noble : pool, rng);
        if (!taken.count(name) && !clashes_with_rulers(name, words)) break;
        name.clear();
    }
    if (name.empty()) {  // every name of the pool is taken: a branch of an existing one
        name = pick(pool.empty() ? x.names.noble : pool, rng);
        int k = 2;
        while (taken.count(name + " (ramo " + std::to_string(k) + ")")) ++k;
        name += " (ramo " + std::to_string(k) + ")";
    }
    std::string id = "fam_" + x.p.tag + "_" + std::to_string(x.s.next_character_id) + "_" + std::to_string(x.s.families.size());
    x.s.dynasties[id] = Dynasty{id, name, x.p.tag, true};
    PoliticalFamily f;
    f.id = id;
    f.polity = x.p.tag;
    f.faction = faction;
    f.rank = rank;
    f.tradition = x.names.id;
    std::vector<std::string> held;
    for (const auto& [pid, ps] : x.s.campaign.provinces)
        if (ps.owner == x.p.tag) held.push_back(pid);
    f.origin = held.empty() ? std::string() : held[static_cast<std::size_t>(rng.range(0, static_cast<int>(held.size()) - 1))];
    const int base = noble_rank(rank) ? 450 : 250;
    f.prestige = std::clamp(base + rng.range(-150, 200) - (emerging ? 200 : 0), 50, 1000);
    f.wealth = std::clamp((rank == "burgher" || rank == "patrician" ? 500 : 350) + rng.range(-150, 250), 50, 1000);
    f.influence = std::clamp(base + rng.range(-150, 150) - (emerging ? 150 : 0), 50, 1000);
    f.loyalty = rng.range(400, 700);
    f.founded = emerging ? x.s.today : 0;
    x.s.families[id] = f;
    x.fams.push_back(id);
    return id;
}

// The best free member of these factions for an office: skills of the office,
// prestige, the family's influence; a little chance. Adults, men first (the
// political offices of the period were held by men; women only when no man is there).
std::uint64_t best_candidate(Ctx& x, const std::vector<std::string>& factions, const std::string& office, const std::set<std::uint64_t>& excluded, Rng& rng) {
    std::uint64_t best = 0;
    int best_score = -1;
    for (const int pass : {0, 1})
        for (std::size_t k = 0; k < factions.size(); ++k) {
            for (const std::string& fam : families_of(x, factions[k]))
                for (const std::uint64_t id : members_of_family(x, fam)) {
                    if (excluded.count(id)) continue;
                    const Character& c = x.s.characters.at(id);
                    if (age_of_c(x.s, c) < 18 || (pass == 0 && c.sex == 'f')) continue;
                    const PoliticalProfile& pp = x.s.political.at(id);
                    const int skill = office.find("marsh") != std::string::npos || office.find("war") != std::string::npos || office.find("command") != std::string::npos
                                          ? pp.military
                                          : (office.find("foreign") != std::string::npos ? pp.diplomacy : pp.administration);
                    const int score = skill * 30 + pp.prestige / 4 + x.s.families.at(fam).influence / 5 + rng.range(0, 60) - static_cast<int>(k) * 120;
                    if (score > best_score) {
                        best_score = score;
                        best = id;
                    }
                }
            if (pass == 0 && best != 0) return best;
        }
    return best;
}

void record_office(GameState& s, std::uint64_t holder, const std::string& title) {
    const auto pit = s.political.find(holder);
    const auto cit = s.characters.find(holder);
    if (pit == s.political.end() || cit == s.characters.end()) return;
    pit->second.appointed = s.today;
    pit->second.career.push_back(std::to_string(from_serial(s.today).year) + ": " + title);
    if (pit->second.career.size() > kOffices) pit->second.career.erase(pit->second.career.begin());
    if (const auto fam = s.families.find(cit->second.dynasty); fam != s.families.end()) {
        fam->second.offices.push_back(format_iso(s.date()) + " " + title + ": " + cit->second.name);
        if (fam->second.offices.size() > kOffices) fam->second.offices.erase(fam->second.offices.begin());
    }
}

void seat(Ctx& x, PoliticalBody& b, Seat& st, std::uint64_t holder) {
    if (st.holder != 0)
        if (auto old = x.s.political.find(st.holder); old != x.s.political.end() && old->second.body == b.id && old->second.office == st.office) {
            old->second.body.clear();
            old->second.office.clear();
        }
    st.holder = holder;
    if (holder == 0) return;
    if (auto pp = x.s.political.find(holder); pp != x.s.political.end()) {
        pp->second.body = b.id;
        pp->second.office = st.office;
        st.faction = pp->second.faction;
    }
    record_office(x.s, holder, st.title + (b.kind == "assembly" || b.kind == "college" ? " (" + b.name + ")" : ""));
}

// Seats of an assembly or college shared by the factions' power (ElectoralSim's
// D'Hondt or Sainte-Laguë), then held by members of those factions.
void apportion(Ctx& x, PoliticalBody& b, const BodyRule& br, Rng& rng) {
    std::vector<std::int64_t> votes;
    for (const std::string& f : br.factions) {
        const Faction* fac = faction_mut(x.p, f);
        votes.push_back(fac && !fac->excluded ? std::max(1, fac->power * (1000 + fac->mobilization / 2) / 1000) : 0);
    }
    const std::vector<int> seats = br.method == "sainte_lague" ? electoral::sainte_lague(votes, br.seats) : electoral::dhondt(votes, br.seats);
    // Keep the members of each faction that keeps its seats; free the others.
    std::map<std::string, int> wanted;
    for (std::size_t i = 0; i < br.factions.size(); ++i) wanted[br.factions[i]] = seats[i];
    std::vector<Seat> kept;
    for (Seat& st : b.seats) {
        if (st.holder != 0 && alive_free(x.s, st.holder) && wanted[st.faction] > 0) {
            --wanted[st.faction];
            kept.push_back(st);
        } else if (st.holder != 0) {
            if (auto pp = x.s.political.find(st.holder); pp != x.s.political.end() && pp->second.body == b.id) {
                pp->second.body.clear();
                pp->second.office.clear();
            }
        }
    }
    b.seats = kept;
    std::set<std::uint64_t> taken = seated(x.p);
    for (const auto& [f, n] : wanted)
        for (int k = 0; k < n; ++k) {
            std::uint64_t who = best_candidate(x, {f}, "seat", taken, rng);
            if (who == 0) {  // a faction with more seats than members: a cousin of one of its families
                const std::vector<std::string> fams = families_of(x, f);
                if (fams.empty()) continue;
                who = make_person(x, fams[static_cast<std::size_t>(rng.range(0, static_cast<int>(fams.size()) - 1))], 'm', rng.range(28, 60), 0, rng);
            }
            Seat st{"seat_" + std::to_string(b.seats.size() + 1), "seggio", 0, f, ""};
            b.seats.push_back(st);
            seat(x, b, b.seats.back(), who);
            taken.insert(who);
        }
    std::stable_sort(b.seats.begin(), b.seats.end(), [](const Seat& a, const Seat& c) { return a.faction < c.faction; });
    for (std::size_t i = 0; i < b.seats.size(); ++i) b.seats[i].office = "seat_" + std::to_string(i + 1);
    b.last_election = x.s.today;
}

const BodyRule* body_rule(const RegimeRule& reg, const std::string& id) {
    for (const BodyRule& b : reg.bodies)
        if (b.id == id) return &b;
    return nullptr;
}

PoliticalBody* body_mut(Polity& p, const std::string& kind_or_id) {
    for (PoliticalBody& b : p.bodies)
        if (b.id == kind_or_id) return &b;
    for (PoliticalBody& b : p.bodies)
        if (b.kind == kind_or_id) return &b;
    return nullptr;
}

const Character* court_ruler(const GameState& s, const std::string& tag) {
    const Character* r = ruler_of(s, tag);
    return r && r->alive() ? r : nullptr;
}

std::string crown_faction(const Polity& p) {
    for (const Faction& f : p.factions)
        if (f.kind == "crown") return f.id;
    return p.factions.empty() ? std::string() : p.factions.front().id;
}

// The court's ruler plays in the politics of his state: leader of the crown's
// faction (in a republic, of the first house), never seated against his will.
void enrol_ruler(Ctx& x) {
    const Character* ruler = court_ruler(x.s, x.p.tag);
    if (!ruler) return;
    const bool republic = x.reg.coalitions && x.p.regime != "constitutional_monarchy";
    const std::string faction = republic && faction_mut(x.p, "house_a") ? "house_a" : crown_faction(x.p);
    PoliticalProfile& pp = x.s.political[ruler->id];
    if (pp.polity.empty()) {
        pp.polity = x.p.tag;
        pp.loyalty = 100;
        pp.ambition = has_trait(*ruler, "ambizioso") ? 80 : 50;
        pp.administration = pp.diplomacy = pp.military = 10;
        pp.prestige = 800;
    }
    pp.faction = faction;
    if (Faction* f = faction_mut(x.p, faction)) f->leader = ruler->id;
}

void fill_office_bodies(Ctx& x, Rng& rng) {
    for (PoliticalBody& b : x.p.bodies) {
        const BodyRule* br = body_rule(x.reg, b.id);
        if (!br) continue;
        if (b.selection == "member_states") {
            for (Seat& st : b.seats) {
                const Character* r = court_ruler(x.s, st.member_of);
                st.holder = r ? r->id : 0;  // a vacant seat stays vacant (Bohemia's vote in 1444)
            }
            continue;
        }
        if (b.selection == "apportioned" || b.selection == "elected") continue;
        if (b.selection == "coalition") continue;  // filled with the government
        std::set<std::uint64_t> taken = seated(x.p);
        // A magistracy is chosen from its council: its members may sit in both (explicit rule).
        if (b.selection == "elected_by")
            if (const PoliticalBody* elector = body_mut(x.p, br->elector))
                for (const Seat& st : elector->seats) taken.erase(st.holder);
        for (std::size_t i = 0; i < b.seats.size() && i < br->offices.size(); ++i) {
            Seat& st = b.seats[i];
            if (st.holder != 0 && alive_free(x.s, st.holder)) continue;
            const OfficeRule& o = br->offices[i];
            std::uint64_t who = 0;
            if (o.id == "head" && x.p.head_term == 0)
                if (const Character* r = court_ruler(x.s, x.p.tag)) who = r->id;  // a doge for life: the court's
            const std::vector<std::string> pref = o.factions.empty() ? std::vector<std::string>{x.p.factions.front().id} : o.factions;
            if (who == 0) who = best_candidate(x, pref, o.id, taken, rng);
            if (who == 0)  // everyone of those factions already sits elsewhere: another member of one of their families
                for (const std::string& f : pref) {
                    const std::vector<std::string> fams = families_of(x, f);
                    if (fams.empty()) continue;
                    who = make_person(x, fams[static_cast<std::size_t>(rng.range(0, static_cast<int>(fams.size()) - 1))], 'm', rng.range(30, 60), 0, rng);
                    break;
                }
            if (who == 0) continue;
            seat(x, b, st, who);
            taken.insert(who);
            // Where the honorific follows the office (Ottoman: a vizier is a Paşa), the name shows it.
            if (!o.honorific.empty())
                if (const auto h = x.names.honorifics.find(o.honorific); h != x.names.honorifics.end()) {
                    Character& c = x.s.characters.at(who);
                    if (c.historical) continue;
                    for (const auto& [key, word] : x.names.honorifics) {
                        const std::string tail = " " + word;
                        if (word.empty() || c.name.size() <= tail.size() || c.name.compare(c.name.size() - tail.size(), tail.size(), tail) != 0) continue;
                        // Still unique among the living of the state, or told apart by the father.
                        std::set<std::string> used;
                        for (const std::uint64_t pid : x.people)
                            if (pid != who && alive_free(x.s, pid)) used.insert(x.s.characters.at(pid).name);
                        std::string renamed = c.name.substr(0, c.name.size() - tail.size()) + " " + h->second;
                        if (used.count(renamed)) {
                            const auto f = x.s.characters.find(c.father);
                            renamed += ", figlio di " + (f != x.s.characters.end() ? f->second.given : pick(x.names.male, rng));
                        }
                        if (!used.count(renamed)) c.name = renamed;
                        break;
                    }
                }
        }
    }
}

// --- power, support, goals ----------------------------------------------------------------------

int seats_of(const Polity& p, const std::string& faction) {
    int n = 0;
    for (const PoliticalBody& b : p.bodies)
        for (const Seat& st : b.seats)
            if (st.holder != 0 && st.faction == faction) ++n;
    return n;
}

int total_seats(const Polity& p) {
    int n = 0;
    for (const PoliticalBody& b : p.bodies)
        for (const Seat& st : b.seats)
            if (st.holder != 0) ++n;
    return n;
}

// How much a faction draws from the society now compared with the start: the mean of
// share / baseline of the groups of its kind (thousandths, within the rules' limits).
int society_multiplier(const PoliticsRules& r, const Polity& p, const std::string& kind) {
    int sum = 0, n = 0;
    for (std::size_t i = 0; i < r.society.size() && i < p.society.size(); ++i) {
        const SocialGroupRule& g = r.society[i];
        if (std::find(g.kinds.begin(), g.kinds.end(), kind) == g.kinds.end() || p.society[i].baseline <= 0) continue;
        sum += std::clamp(p.society[i].share * 1000 / p.society[i].baseline, r.society_min, r.society_max);
        ++n;
    }
    return n == 0 ? 1000 : sum / n;
}

void update_power(Ctx& x) {
    const Era& era = x.r.era(year_of(x.s));
    std::vector<std::int64_t> raw;
    for (Faction& f : x.p.factions) {
        const FactionRule* fr = x.reg.faction(f.id);
        int mult = 1000;
        if (const auto it = era.weights.find(f.id); it != era.weights.end()) mult = it->second;
        else if (const auto k = era.weights.find(f.kind); k != era.weights.end()) mult = k->second;
        // The regime's weight, the era, the society's change since the start (docs/politics/README.md).
        std::int64_t v = static_cast<std::int64_t>(fr ? fr->weight : 100) * mult / 1000 * society_multiplier(x.r, x.p, f.kind) / 1000 * 4;
        for (const std::string& fam : families_of(x, f.id)) v += x.s.families.at(fam).influence / 3;
        v += 30LL * seats_of(x.p, f.id);
        if (f.kind == "electors") v += 60LL * seats_of(x.p, f.id);
        raw.push_back(std::max<std::int64_t>(1, v));
    }
    const std::vector<int> share = electoral::hare_quota(raw, 1000);  // ElectoralSim: largest remainder, sums to 1000
    for (std::size_t i = 0; i < x.p.factions.size(); ++i) x.p.factions[i].power = share[i];
}

int interest_effect(const GameState& s, const Polity& p, const Faction& f, const std::string& interest) {
    const auto c = s.countries.find(p.tag);
    const int tax = c == s.countries.end() ? 1 : c->second.tax_level;
    const std::int64_t stability = c == s.countries.end() ? 0 : c->second.stability;
    const bool war = at_war_any(s, p.tag);
    const int power_share = std::max(1, f.power), total = std::max(1, total_seats(p));
    if (interest == "low_taxes") return tax >= 2 ? -120 : (tax == 0 ? 60 : 0);
    if (interest == "high_taxes") return tax >= 2 ? 50 : (tax == 0 ? -80 : 0);
    if (interest == "centralization") return p.centralization / 8;
    if (interest == "autonomy") return -p.centralization / 8;
    if (interest == "war") return war ? 50 : -20;
    if (interest == "peace") return war ? -90 : 20;
    if (interest == "trade") return c != s.countries.end() && c->second.treasury > 0 ? 30 : -30;
    if (interest == "church") return f.concessions > 0 ? 30 : 0;
    if (interest == "offices") return (seats_of(p, f.id) * 1000 / total - power_share) * 2 / 5;
    if (interest == "order") return static_cast<int>(stability / 1000) * 30 - p.crisis.level * 40;
    if (interest == "reform") return p.reforms_blocked ? -60 : 10;
    if (interest == "tradition") return 10 - (p.revolution.active ? 60 : 0);
    return 0;
}

// The causes of a faction's support, each with its weight: one computation for the
// monthly update and for the panel's "perché". `people`: the state's political people.
std::vector<std::pair<int, std::string>> support_parts(const GameState& s, const PoliticsRules& r, const Polity& p, const Faction& f, const std::vector<std::uint64_t>& people,
                                                       int* loyalty_out) {
    std::vector<std::pair<int, std::string>> parts;
    auto add = [&](int v, std::string why) {
        if (v != 0) parts.emplace_back(v, std::move(why));
    };
    for (const std::string& i : f.interests) {
        const auto it = r.interests.find(i);
        add(interest_effect(s, p, f, i), it == r.interests.end() ? i : it->second);
    }
    if (f.in_government) add(80, "è al governo");
    if (f.excluded) add(-100, "esclusa dalle istituzioni");
    add(f.concessions / 2, "concessioni ricevute");
    add(f.promises / 3, "incarichi promessi");
    add(-f.repression * 3 / 2, "repressioni subite");
    add(-f.grievance, "rancori recenti (scandali, perdite, crisi)");
    if (const auto c = s.countries.find(p.tag); c != s.countries.end() && c->second.treasury < 0) add(-60, "tesoro in deficit");
    const Character* ruler = court_ruler(s, p.tag);
    if (ruler && (f.kind == "military" || f.kind == "nobility") && (has_trait(*ruler, "aggressivo") || has_trait(*ruler, "ambizioso"))) add(30, "un sovrano bellicoso");
    if (ruler && f.kind == "burghers" && has_trait(*ruler, "aggressivo")) add(-30, "un sovrano aggressivo");
    if (ruler && has_trait(*ruler, "diplomatico")) add(10, "un sovrano diplomatico");
    // Its people: ambitious members who do not love the regime pull against the government.
    int members = 0, pull = 0, loyalty = 0;
    for (const std::uint64_t id : people) {
        const auto pp = s.political.find(id);
        if (pp == s.political.end() || pp->second.faction != f.id || !alive_free(s, id)) continue;
        ++members;
        loyalty += pp->second.loyalty;
        if (pp->second.loyalty < 40) pull += pp->second.ambition - 40;
    }
    if (members > 0) add(-std::max(0, pull / members), "membri ambiziosi e poco leali");
    if (loyalty_out) *loyalty_out = members > 0 ? loyalty * 10 / members : -1;
    return parts;
}

void update_support(Ctx& x) {
    for (Faction& f : x.p.factions) {
        int loyalty = -1;
        int target = 520;
        for (const auto& [v, why] : support_parts(x.s, x.r, x.p, f, x.people, &loyalty)) target += v;
        if (loyalty >= 0) f.loyalty = loyalty;
        if (f.kind == "crown") target = std::max(target, 650);
        target = std::clamp(target, 0, 1000);
        f.support_government += (target - f.support_government) / 4;
        int regime = (f.support_government + x.p.legitimacy) / 2 + (f.loyalty - 500) / 4 - f.repression - (f.excluded ? 150 : 0);
        if (f.kind == "crown") regime = std::max(regime, 750);
        regime = std::clamp(regime, 0, 1000);
        f.support_regime += (regime - f.support_regime) / 4;
        // What it wants.
        f.goal = f.support_government >= x.r.support_ok ? "keep"
                 : f.support_regime >= x.r.regime_ok    ? "change_government"
                 : f.support_regime >= 250              ? "reform_regime"
                                                        : "overthrow_regime";
        // It organises and mobilises when it wants change; repression and time undo it.
        const std::uint64_t lead = f.leader;
        const int lead_skill = lead && x.s.political.count(lead) ? x.s.political.at(lead).administration * 10 + x.s.political.at(lead).ambition * 3 : 150;
        int wealth = 0;
        for (const std::string& fam : families_of(x, f.id)) wealth += x.s.families.at(fam).wealth;
        if (f.goal != "keep") {
            f.mobilization = std::min(1000, f.mobilization + (1000 - f.support_government) / 40 + (f.excluded ? 10 : 0));
            f.organization = std::min(1000, f.organization + lead_skill / 60 + wealth / 800);
        } else {
            f.mobilization = f.mobilization * 9 / 10;
            f.organization = f.organization * 19 / 20;
        }
        f.concessions = f.concessions * 9 / 10;
        f.grievance = f.grievance * 24 / 25;
        f.repression = f.repression * 19 / 20;
        f.promises = f.promises * 9 / 10;
    }
    // The army follows the factions that have its officers.
    std::int64_t w = 0, sum = 0;
    for (const Faction& f : x.p.factions) {
        const std::int64_t weight = static_cast<std::int64_t>(f.army_influence) * std::max(1, f.power);
        w += weight;
        sum += weight * f.support_regime;
    }
    x.p.army_loyalty = w > 0 ? static_cast<int>(sum / w) : 700;
}

// Grievances: what goes wrong for a faction, as ElectoralSim's hazards (scandals,
// economic crises, defections): more likely in a deficit, at war, with low
// stability, under an ambitious leader who does not love the regime; they fade.
void grievances(Ctx& x, Rng& rng) {
    const auto c = x.s.countries.find(x.p.tag);
    const bool deficit = c != x.s.countries.end() && c->second.last_month.balance() < 0;
    const bool unstable = c != x.s.countries.end() && c->second.stability < 0;
    const bool war = at_war_any(x.s, x.p.tag);
    const Character* ruler = court_ruler(x.s, x.p.tag);
    const bool new_ruler = ruler && !ruler->historical && x.s.courts.count(x.p.tag) && x.s.today - x.s.courts.at(x.p.tag).reign_start < 730;
    for (Faction& f : x.p.factions) {
        if (f.kind == "crown") continue;
        int permille = 9 + (deficit ? 6 : 0) + (war ? 6 : 0) + (unstable ? 8 : 0) + (new_ruler ? 8 : 0) + (f.excluded ? 6 : 0);
        if (f.leader && x.s.political.count(f.leader)) {
            const PoliticalProfile& lp = x.s.political.at(f.leader);
            if (lp.ambition > 70 && lp.loyalty < 40) permille += 12;
        }
        if (rng.range(0, 999) < permille) f.grievance = std::min(600, f.grievance + rng.range(120, 320));
    }
}

void pick_leaders(Ctx& x) {
    const Character* ruler = court_ruler(x.s, x.p.tag);
    for (Faction& f : x.p.factions) {
        if (ruler && x.s.political.count(ruler->id) && x.s.political.at(ruler->id).faction == f.id) {
            f.leader = ruler->id;
            continue;
        }
        if (f.leader && alive_free(x.s, f.leader) && x.s.political.count(f.leader) && x.s.political.at(f.leader).faction == f.id) continue;
        std::uint64_t best = 0;
        int score = -1;
        for (const std::uint64_t id : x.people) {
            const PoliticalProfile& pp = x.s.political.at(id);
            if (pp.faction == f.id && alive_free(x.s, id) && age_of_c(x.s, x.s.characters.at(id)) >= 18) {
                const int v = pp.prestige + pp.ambition * 3 + (pp.office.empty() ? 0 : 150);
                if (v > score) {
                    score = v;
                    best = id;
                }
            }
        }
        f.leader = best;
    }
    // Family factions of a republic carry the name of their leading family.
    for (Faction& f : x.p.factions) {
        const FactionRule* fr = x.reg.faction(f.id);
        if (!fr || fr->name.find("{family}") == std::string::npos) continue;
        if (ruler && f.leader == ruler->id) {
            f.name = "Parte di " + (ruler->short_name.empty() ? ruler->name : ruler->short_name);
            continue;
        }
        std::string best;
        int inf = -1;
        for (const std::string& fam : families_of(x, f.id))
            if (x.s.families.at(fam).influence > inf) {
                inf = x.s.families.at(fam).influence;
                best = x.s.dynasties.at(fam).name;
            }
        f.name = replace_all(fr->name, "{family}", best.empty() ? "senza capo" : best);
    }
}

// --- government ---------------------------------------------------------------------------------

std::vector<std::vector<double>> positions(const Polity& p, const std::vector<int>& idx) {
    std::vector<std::vector<double>> out;
    for (const int i : idx) {
        const Faction& f = p.factions[static_cast<std::size_t>(i)];
        out.push_back({f.centralization / 1000.0, f.tradition / 1000.0});
    }
    return out;
}

// Seats of each faction in the state's main assembly (coalition regimes), otherwise its power.
std::vector<std::int64_t> weights_for_majority(const Polity& p) {
    const PoliticalBody* assembly = nullptr;
    for (const PoliticalBody& b : p.bodies)
        if (b.kind == "assembly") {
            assembly = &b;
            break;
        }
    std::vector<std::int64_t> out;
    for (const Faction& f : p.factions) {
        if (assembly) {
            std::int64_t n = 0;
            for (const Seat& st : assembly->seats)
                if (st.holder != 0 && st.faction == f.id) ++n;
            out.push_back(n);
        } else {
            out.push_back(f.excluded ? 0 : f.power);
        }
    }
    return out;
}

void fill_cabinet(Ctx& x, Rng& rng) {
    for (PoliticalBody& b : x.p.bodies) {
        if (b.selection != "coalition") continue;
        const BodyRule* br = body_rule(x.reg, b.id);
        if (!br) continue;
        std::vector<int> coalition;
        for (std::size_t i = 0; i < x.p.factions.size(); ++i)
            if (x.p.factions[i].in_government) coalition.push_back(static_cast<int>(i));
        if (coalition.empty()) continue;
        const std::vector<std::int64_t> seats = weights_for_majority(x.p);
        std::vector<std::vector<double>> pos;
        for (const Faction& f : x.p.factions) pos.push_back({f.centralization / 1000.0, f.tradition / 1000.0});
        const std::vector<int> ls = electoral::laver_shepsle(coalition, seats, pos);  // ElectoralSim: the median member holds each portfolio
        int largest = coalition.front();
        for (const int c : coalition)
            if (seats[static_cast<std::size_t>(c)] > seats[static_cast<std::size_t>(largest)]) largest = c;
        std::set<std::uint64_t> taken = seated(x.p);
        for (const Seat& st : b.seats) taken.erase(st.holder);
        for (std::size_t i = 0; i < b.seats.size(); ++i) {
            const int who_faction = i == 0 ? largest : (ls.empty() ? largest : ls[(i - 1) % ls.size()]);
            const std::string fid = x.p.factions[static_cast<std::size_t>(std::max(0, who_faction))].id;
            if (b.seats[i].holder != 0 && alive_free(x.s, b.seats[i].holder) && b.seats[i].faction == fid) continue;
            const std::uint64_t who = best_candidate(x, {fid}, br->offices[i].id, taken, rng);
            seat(x, b, b.seats[i], who);
            taken.insert(who);
        }
    }
}

// The government: in coalition regimes the most cohesive minimum connected winning
// coalition of the assembly (ElectoralSim's form_government), its strain and
// predicted stability; elsewhere the ruler (or the first magistrate) and his council.
bool form_government(Ctx& x, Rng& rng, const std::vector<std::string>& unwilling = {}) {
    Government& g = x.p.government;
    for (Faction& f : x.p.factions) f.in_government = false;
    if (x.reg.coalitions) {
        std::vector<std::int64_t> seats = weights_for_majority(x.p);
        for (std::size_t i = 0; i < x.p.factions.size(); ++i)
            if (x.p.factions[i].excluded || std::find(unwilling.begin(), unwilling.end(), x.p.factions[i].id) != unwilling.end()) seats[i] = 0;
        std::vector<int> all(x.p.factions.size());
        std::iota(all.begin(), all.end(), 0);
        const electoral::Formation fm = electoral::form_government(seats, positions(x.p, all), x.r.majority, x.r.cohesion_distance);
        if (!fm.success) return false;
        g.coalition.clear();
        for (const int m : fm.members) {
            x.p.factions[static_cast<std::size_t>(m)].in_government = true;
            g.coalition.push_back(x.p.factions[static_cast<std::size_t>(m)].id);
        }
        g.strain = static_cast<int>(std::lround(fm.strain * 1000));
        g.stability = static_cast<int>(std::lround(fm.stability * 1000));
        g.formed = x.s.today;
        fill_cabinet(x, rng);
        // The leader: the head of the republic, or the leader of the largest coalition faction.
        g.leader = 0;
        for (const PoliticalBody& b : x.p.bodies)
            if (b.kind == "magistracy" && !b.seats.empty()) g.leader = b.seats.front().holder;
        if (g.leader == 0)
            for (const PoliticalBody& b : x.p.bodies)
                if (b.selection == "coalition" && !b.seats.empty()) g.leader = b.seats.front().holder;
        return true;
    }
    g.coalition.clear();
    for (Faction& f : x.p.factions)
        if (seats_of(x.p, f.id) > 0 && !f.excluded) {
            const PoliticalBody* council = body_mut(x.p, "council");
            bool in_council = false;
            if (council)
                for (const Seat& st : council->seats) in_council = in_council || (st.holder != 0 && st.faction == f.id);
            if (in_council || f.kind == "crown") {
                f.in_government = true;
                g.coalition.push_back(f.id);
            }
        }
    const Character* ruler = court_ruler(x.s, x.p.tag);
    g.leader = ruler ? ruler->id : 0;
    if (g.leader == 0)
        for (const PoliticalBody& b : x.p.bodies)
            if ((b.kind == "council" || b.kind == "magistracy") && !b.seats.empty()) {
                g.leader = b.seats.front().holder;
                break;
            }
    g.strain = 0;
    g.stability = 700;
    if (g.formed == 0) g.formed = x.s.today;
    return true;
}

int government_support(const Polity& p, const PoliticsRules& r, bool coalitions) {
    if (coalitions) {
        const std::vector<std::int64_t> seats = weights_for_majority(p);
        const std::int64_t total = std::accumulate(seats.begin(), seats.end(), std::int64_t{0});
        std::int64_t with = 0;
        for (std::size_t i = 0; i < p.factions.size(); ++i)
            if (p.factions[i].in_government && p.factions[i].support_government >= r.support_ok) with += seats[i];
        return total > 0 ? static_cast<int>(with * 1000 / total) : 0;
    }
    int with = 0;
    for (const Faction& f : p.factions)
        if (f.support_government >= 500) with += f.power;
    return with;
}

// --- uprisings ----------------------------------------------------------------------------------

int wealth_of(const GameState& s, const Polity& p, const std::string& faction) {
    int w = 0;
    for (const std::string& fam : families_of_state(s, p, faction)) w += s.families.at(fam).wealth;
    return w;
}

void desert(GameState& s, const PoliticsRules& r, Polity& p) {
    // Disloyal soldiers leave the regime's armies and join the rebels: real men, from real regiments.
    int lost = 0;
    const int share = r.desertion_monthly * std::max(0, 1000 - p.army_loyalty) / 1000;
    for (auto& [id, a] : s.armies) {
        if (a.owner != p.tag) continue;
        for (Regiment& reg : a.regiments) {
            const int gone = reg.men * share / 1000;
            reg.men -= gone;
            lost += gone;
        }
    }
    p.revolution.rebels += lost;
    p.revolution.loyal = std::max(0, p.revolution.loyal - lost);
}

void exile(GameState& s, std::uint64_t id, Polity& p) {
    auto pp = s.political.find(id);
    if (pp == s.political.end()) return;
    pp->second.exiled = true;
    for (PoliticalBody& b : p.bodies)
        for (Seat& st : b.seats)
            if (st.holder == id) st.holder = 0;
    pp->second.body.clear();
    pp->second.office.clear();
}

}  // namespace

// --- rules loading ------------------------------------------------------------------------------

const FactionRule* RegimeRule::faction(const std::string& which) const {
    for (const FactionRule& f : factions)
        if (f.id == which) return &f;
    return nullptr;
}
const RegimeRule* PoliticsRules::regime(const std::string& id) const {
    const auto it = regimes.find(id);
    return it == regimes.end() ? nullptr : &it->second;
}
const Era& PoliticsRules::era(int year) const {
    static const Era none;
    const Era* out = eras.empty() ? &none : &eras.front();
    for (const Era& e : eras)
        if (e.from <= year) out = &e;
    return *out;
}

std::optional<PoliticsRules> load_politics_rules(const std::filesystem::path& politics, const std::filesystem::path& names, geo::IssueLog& log) {
    try {
        std::ifstream in_rules(politics, std::ios::binary), in_names(names, std::ios::binary);
        if (!in_rules || !in_names) throw std::runtime_error("file non leggibile");
        const json j = json::parse(in_rules), n = json::parse(in_names);
        PoliticsRules r;
        const json& t = j.at("thresholds");
        r.majority = t.at("majority");
        r.support_ok = t.at("support_ok");
        r.regime_ok = t.at("regime_ok");
        r.control_lost = t.at("control_lost");
        r.revolution_opposition = t.at("revolution_opposition");
        r.anti_regime_share = t.at("anti_regime_share");
        r.organization_min = t.at("organization_min");
        r.mobilization_min = t.at("mobilization_min");
        r.army_loyal = t.at("army_loyal");
        r.army_deserts = t.at("army_deserts");
        r.cohesion_distance = t.at("cohesion_distance");
        r.cooldown_years = t.at("cooldown_years");
        r.revolt_months_min = t.at("revolt_months_min");
        r.revolt_months_max = t.at("revolt_months_max");
        const json& e = j.at("effects");
        r.tax_crisis = e.at("tax_crisis").get<std::vector<int>>();
        r.stability_crisis = e.at("stability_crisis_monthly").get<std::vector<int>>();
        r.tax_per_centralization = e.at("tax_per_centralization");
        r.tax_min = e.at("tax_min");
        r.tax_max = e.at("tax_max");
        r.desertion_monthly = e.at("desertion_monthly");
        r.rebel_men_per_wealth = e.at("rebel_men_per_wealth");
        r.rebel_men_max_share = e.at("rebel_men_max_share");
        r.civil_war_treasury_monthly = e.at("civil_war_treasury_monthly");
        if (r.tax_crisis.size() != 4 || r.stability_crisis.size() != 4) throw std::runtime_error("tax_crisis e stability_crisis_monthly vogliono 4 valori (livelli 0-3)");
        for (const auto& [id, v] : j.at("interests").items()) r.interests[id] = v.at("name").get<std::string>();
        for (const json& er : j.at("eras")) {
            Era x;
            x.from = er.at("from");
            x.name = er.at("name");
            for (const auto& [k, v] : er.at("weights").items()) x.weights[k] = v.get<int>();
            r.eras.push_back(x);
        }
        for (const json& m : j.at("mortality")) r.mortality.emplace_back(m.at(0).get<int>(), m.at(1).get<int>());
        for (const auto& [id, rj] : j.at("regimes").items()) {
            if (id.starts_with("$") || rj.contains("like")) continue;  // phase 3.1: "like" below, once its base is read
            RegimeRule g;
            g.id = id;
            g.name = rj.at("name");
            g.elections = rj.value("elections", false);
            g.coalitions = rj.value("coalitions", false);
            g.election_years = rj.value("election_years", 0);
            g.reform_to = rj.value("reform_to", "");
            g.centralize_to = rj.value("centralize_to", "");
            g.overthrow_to = rj.value("overthrow_to", "");
            for (const json& fj : rj.at("factions")) {
                FactionRule f;
                f.id = fj.at("id");
                f.name = fj.at("name");
                f.kind = fj.at("kind");
                f.weight = fj.at("weight");
                f.rank = fj.at("rank");
                f.families = fj.at("families");
                f.centralization = fj.at("positions").at(0);
                f.tradition = fj.at("positions").at(1);
                f.interests = strings(fj, "interests");
                f.army = fj.value("army", 0);
                f.excluded = fj.value("excluded", false);
                for (const std::string& i : f.interests)
                    if (!r.interests.count(i)) throw std::runtime_error("regime " + id + ", fazione " + f.id + ": interesse " + i + " inesistente");
                g.factions.push_back(f);
            }
            for (const json& bj : rj.at("bodies")) {
                BodyRule b;
                b.id = bj.at("id");
                b.name = bj.at("name");
                b.kind = bj.at("kind");
                b.selection = bj.at("selection");
                b.seats = bj.value("seats", 0);
                b.method = bj.value("method", "dhondt");
                b.faction = bj.value("faction", "");
                b.elector = bj.value("elector", "");
                b.threshold = bj.value("threshold", 500);
                b.only_with_estates = bj.value("only_with_estates", false);
                b.factions = strings(bj, "factions");
                if (bj.contains("offices"))
                    for (const json& oj : bj.at("offices")) b.offices.push_back({oj.at("id"), oj.at("name"), oj.value("honorific", ""), strings(oj, "factions")});
                if (bj.contains("members"))
                    for (const json& mj : bj.at("members")) b.members.push_back({mj.at("tag"), mj.at("name")});
                for (const std::string& f : b.factions)
                    if (!g.faction(f)) throw std::runtime_error("regime " + id + ", corpo " + b.id + ": fazione " + f + " inesistente");
                for (const OfficeRule& o : b.offices)
                    for (const std::string& f : o.factions)
                        if (!g.faction(f)) throw std::runtime_error("regime " + id + ", incarico " + o.id + ": fazione " + f + " inesistente");
                g.bodies.push_back(b);
            }
            if (g.factions.empty() || g.bodies.empty()) throw std::runtime_error("regime " + id + " senza fazioni o senza istituzioni");
            r.regimes[id] = g;
        }
        // Phase 3.1: a regime with "like" has the factions and institutions of another one (no invented councils) and its
        // own name and passages.
        for (const auto& [id, rj] : j.at("regimes").items()) {
            if (id.starts_with("$") || !rj.contains("like")) continue;
            const std::string base = rj.at("like");
            const auto b = r.regimes.find(base);
            if (b == r.regimes.end()) throw std::runtime_error("regime " + id + ": come " + base + ", inesistente o a sua volta derivato");
            RegimeRule g = b->second;
            g.id = id;
            g.name = rj.at("name");
            g.elections = rj.value("elections", g.elections);
            g.coalitions = rj.value("coalitions", g.coalitions);
            g.election_years = rj.value("election_years", g.election_years);
            g.reform_to = rj.value("reform_to", "");
            g.centralize_to = rj.value("centralize_to", "");
            g.overthrow_to = rj.value("overthrow_to", "");
            r.regimes[id] = g;
        }
        for (const auto& [id, g] : r.regimes)
            for (const std::string* to : {&g.reform_to, &g.centralize_to, &g.overthrow_to})
                if (!to->empty() && !r.regimes.count(*to)) throw std::runtime_error("regime " + id + ": passaggio a " + *to + " inesistente");
        const json& as = j.at("assignment");
        for (const auto& [k, v] : as.at("tags").items()) r.by_tag[k] = v.get<std::string>();
        for (const auto& [k, v] : as.at("types").items()) r.by_type[k] = v.get<std::string>();
        r.lineage_regions = strings(as, "lineage_regions");
        r.lineage_types = strings(as, "lineage_types");
        for (const auto& m : {r.by_tag, r.by_type})
            for (const auto& [k, v] : m)
                if (!r.regimes.count(v)) throw std::runtime_error("assegnazione " + k + ": regime " + v + " inesistente");
        for (const auto& [k, v] : j.at("estates").items())
            if (k != "$comment") r.estates[k] = v.get<std::string>();
        for (const auto& [k, v] : j.at("republic_heads").items())
            if (k != "$comment") r.republic_heads[k] = {v.at(0).get<std::string>(), v.at(1).get<int>()};
        for (const auto& [id, tj] : n.at("traditions").items()) {
            NameRules nr;
            nr.id = id;
            nr.pattern = tj.value("pattern", "{given} {surname}");
            nr.unique = tj.value("unique", "");
            nr.patronymic = tj.value("patronymic", "");
            nr.male = strings(tj, "male");
            nr.female = strings(tj, "female");
            nr.noble = strings(tj, "noble");
            nr.common = strings(tj, "common");
            if (tj.contains("honorifics"))
                for (const auto& [k, v] : tj.at("honorifics").items()) nr.honorifics[k] = v.get<std::string>();
            if (nr.male.size() < 8 || nr.noble.size() < 6 || nr.common.size() < 6) throw std::runtime_error("tradizione " + id + ": troppo pochi nomi");
            r.names[id] = nr;
        }
        if (j.contains("society")) {
            const json& so = j.at("society");
            r.urban_development = so.at("urban_development");
            r.society_min = so.at("effect_min");
            r.society_max = so.at("effect_max");
            for (const auto& [k, v] : so.at("drivers").items())
                if (k != "$comment") r.driver_names[k] = v.get<std::string>();
            for (const json& gj : so.at("groups")) {
                SocialGroupRule g;
                g.id = gj.at("id");
                g.name = gj.at("name");
                g.base = gj.at("base");
                g.kinds = strings(gj, "kinds");
                for (const auto& [k, v] : gj.at("drivers").items()) {
                    if (!r.driver_names.count(k)) throw std::runtime_error("gruppo sociale " + g.id + ": fattore " + k + " inesistente");
                    g.drivers[k] = v.get<int>();
                }
                r.society.push_back(g);
            }
        }
        for (const auto& [k, v] : n.at("nations").items())
            if (k != "$comment") r.name_by_tag[k] = v.get<std::string>();
        for (const auto& [k, v] : n.at("cultures").items())
            if (k != "$comment") r.name_by_culture[k] = v.get<std::string>();
        for (const auto& m : {r.name_by_tag, r.name_by_culture})
            for (const auto& [k, v] : m)
                if (!r.names.count(v)) throw std::runtime_error("nomi di " + k + ": tradizione " + v + " inesistente");
        return r;
    } catch (const std::exception& ex) {
        log.error("politics.rules", politics.generic_string() + ": " + ex.what());
        return std::nullopt;
    }
}

std::string regime_of(const PoliticsRules& r, const world::Nation& n) {
    if (const auto it = r.by_tag.find(n.tag); it != r.by_tag.end()) return it->second;
    const std::string macro = n.region.substr(0, n.region.find('/'));
    const bool muslim = std::any_of(n.religions.begin(), n.religions.end(), [](const std::string& x) { return x.find("Islam") != std::string::npos; });
    const bool lineage_region = std::find(r.lineage_regions.begin(), r.lineage_regions.end(), macro) != r.lineage_regions.end();
    const bool lineage_type = std::find(r.lineage_types.begin(), r.lineage_types.end(), n.entity_type) != r.lineage_types.end();
    if (lineage_region && lineage_type) return muslim ? "sultanate" : "sacred_kingdom";
    if (muslim && (n.entity_type == "kingdom" || n.entity_type == "empire")) return "sultanate";
    if (const auto it = r.by_type.find(n.entity_type); it != r.by_type.end()) return it->second;
    return "feudal_monarchy";
}

std::string family_name(const PoliticsRules& r, const std::string& tradition, const std::string& rank, Rng& rng) {
    const auto it = r.names.find(tradition);
    if (it == r.names.end()) return {};
    return pick(noble_rank(rank) ? it->second.noble : it->second.common, rng);
}

// --- building -----------------------------------------------------------------------------------

namespace {

void build_bodies(Ctx& x) {
    x.p.bodies.clear();
    for (const BodyRule& br : x.reg.bodies) {
        if (br.only_with_estates && !x.r.estates.count(x.p.tag)) continue;
        PoliticalBody b;
        b.id = br.id;
        b.name = br.only_with_estates ? x.r.estates.at(x.p.tag) : br.name;
        if (br.id == "chapter" && x.p.tag == "STA") b.name = "Collegio dei cardinali";
        b.kind = br.kind;
        b.selection = br.selection;
        b.threshold = br.threshold;
        for (const OfficeRule& o : br.offices) {
            std::string title = o.name;
            if (o.id == "head" && !x.p.head_title.empty()) title = x.p.head_title;
            b.seats.push_back({o.id, title, 0, "", ""});
        }
        for (const MemberStateRule& m : br.members) b.seats.push_back({"elector_" + m.tag, m.name, 0, br.faction, m.tag});
        x.p.bodies.push_back(b);
    }
}

void build_factions(Ctx& x, Rng& rng, bool keep_families) {
    std::vector<Faction> old = x.p.factions;
    x.p.factions.clear();
    for (const FactionRule& fr : x.reg.factions) {
        Faction f;
        f.id = fr.id;
        f.name = fr.name;
        f.kind = fr.kind;
        f.centralization = fr.centralization;
        f.tradition = fr.tradition;
        f.interests = fr.interests;
        f.army_influence = fr.army;
        f.excluded = fr.excluded;
        f.support_government = 560;
        f.support_regime = 620;
        x.p.factions.push_back(f);
    }
    if (!keep_families) {
        for (const FactionRule& fr : x.reg.factions)
            for (int k = 0; k < fr.families; ++k) {
                const std::string fam = make_family(x, fr.id, fr.rank, rng, false);
                const int head_age = rng.range(34, 64);
                const std::uint64_t head = make_person(x, fam, 'm', head_age, 0, rng);
                if (fr.kind != "clergy") make_person(x, fam, rng.range(0, 999) < 250 ? 'f' : 'm', head_age - rng.range(18, 32), head, rng);
                else make_person(x, fam, 'm', rng.range(24, 50), 0, rng);  // a priest of the same house, not a son
            }
        return;
    }
    // A new regime: families keep their people and join the faction of their rank.
    for (auto& [id, f] : x.s.families) {
        if (f.polity != x.p.tag || f.extinct) continue;
        std::string to;
        for (const FactionRule& fr : x.reg.factions)
            if (fr.rank == f.rank && to.empty()) to = fr.id;
        if (to.empty())
            for (const FactionRule& fr : x.reg.factions)
                if (noble_rank(fr.rank) == noble_rank(f.rank) && to.empty()) to = fr.id;
        if (to.empty()) to = x.reg.factions.front().id;
        f.faction = to;
    }
    for (auto& [id, pp] : x.s.political) {
        if (pp.polity != x.p.tag) continue;
        const auto c = x.s.characters.find(id);
        if (c == x.s.characters.end()) continue;
        const auto fam = x.s.families.find(c->second.dynasty);
        pp.faction = fam != x.s.families.end() ? fam->second.faction : crown_faction(x.p);
        pp.body.clear();
        pp.office.clear();
    }
    // Factions of the new order with no family get new ones: the new men rise.
    for (const FactionRule& fr : x.reg.factions)
        if (families_of(x, fr.id).empty() && fr.families > 0) {
            const std::string fam = make_family(x, fr.id, fr.rank, rng, true);
            const int head_age = rng.range(34, 52);
            const std::uint64_t head = make_person(x, fam, 'm', head_age, 0, rng);
            make_person(x, fam, 'm', head_age - rng.range(18, 30), head, rng);
            note(x.s, x.p, "politics", nation_name(x.s, x.p.tag) + ": emerge la famiglia " + x.s.dynasties.at(fam).name + " (" + fr.name + ")");
        }
    (void)old;
}

void build_polity(GameState& s, const PoliticsRules& r, const DynastyRules& d, const world::Nation& n) {
    Polity& p = s.polities[n.tag];
    p.tag = n.tag;
    p.regime = regime_of(r, n);
    const RegimeRule& reg = *r.regime(p.regime);
    if (const auto h = r.republic_heads.find(n.tag); h != r.republic_heads.end()) {
        p.head_title = h->second.first;
        p.head_term = h->second.second;
    } else if (reg.id == "oligarchic_republic") {
        p.head_title = "capo della repubblica";
        p.head_term = 12;
    }
    Ctx x(s, r, d, p, reg);
    Rng rng = Rng::stream(s.seed, "politics:" + n.tag, s.start_day);
    p.centralization = p.regime == "imperial_bureaucracy" ? 500 : p.regime == "sultanate" ? 300 : p.regime == "confederal" || p.regime == "imperial_diet" ? -600 : -200;
    p.legitimacy = court_ruler(s, n.tag) && court_ruler(s, n.tag)->historical ? 680 : 600;
    update_society(s, r, n.tag);
    build_factions(x, rng, false);
    build_bodies(x);
    enrol_ruler(x);
    update_power(x);
    for (PoliticalBody& b : p.bodies)
        if (b.selection == "apportioned" || b.selection == "elected")
            if (const BodyRule* br = body_rule(reg, b.id)) apportion(x, b, *br, rng);
    fill_office_bodies(x, rng);
    update_power(x);
    pick_leaders(x);
    form_government(x, rng);
    for (int k = 0; k < 6; ++k) update_support(x);  // settle: the state at the start, not after six months of history
    p.government.support = government_support(p, r, reg.coalitions);
}

}  // namespace

void build_polities(GameState& s, const PoliticsRules& r, const DynastyRules& d) {
    for (const world::Nation& n : s.campaign.nations)
        if (!s.polities.count(n.tag)) build_polity(s, r, d, n);
}

// --- analysis --------------------------------------------------------------------------------------

const Polity* polity_of(const GameState& s, const std::string& tag) {
    const auto it = s.polities.find(tag);
    return it == s.polities.end() ? nullptr : &it->second;
}

const Faction* faction_of(const Polity& p, const std::string& id) {
    for (const Faction& f : p.factions)
        if (f.id == id) return &f;
    return nullptr;
}

int army_men(const GameState& s, const std::string& tag) {
    int n = 0;
    for (const auto& [id, a] : s.armies)
        if (a.owner == tag) n += a.men();
    return n;
}

OppositionAnalysis analyse_opposition(const GameState& s, const PoliticsRules& r, const std::string& tag) {
    OppositionAnalysis a;
    const Polity* p = polity_of(s, tag);
    if (!p) return a;
    std::vector<int> opp;
    std::int64_t org = 0, mob = 0;
    for (std::size_t i = 0; i < p->factions.size(); ++i) {
        const Faction& f = p->factions[i];
        if (f.support_government >= r.support_ok) continue;
        a.opposition += f.power;
        if (f.goal == "change_government") a.change_government += f.power;
        else if (f.goal == "reform_regime") a.reform_regime += f.power;
        else if (f.goal == "overthrow_regime") a.overthrow_regime += f.power;
        opp.push_back(static_cast<int>(i));
        org += static_cast<std::int64_t>(f.organization) * f.power;
        mob += static_cast<std::int64_t>(f.mobilization) * f.power;
    }
    if (a.opposition > 0) {
        a.organization = static_cast<int>(org / a.opposition);
        a.mobilization = static_cast<int>(mob / a.opposition);
    }
    // Fragmented: no connected majority of the opposition on the policy line (ElectoralSim's MCW).
    if (opp.size() > 1) {
        std::vector<std::int64_t> seats;
        std::vector<double> pos;
        for (const int i : opp) {
            seats.push_back(p->factions[static_cast<std::size_t>(i)].power);
            pos.push_back(p->factions[static_cast<std::size_t>(i)].centralization / 1000.0);
        }
        a.fragmented = electoral::minimum_connected_winning(seats, pos, 500, r.cohesion_distance).empty();
    }
    a.capable = a.organization >= r.organization_min && a.mobilization >= r.mobilization_min;
    const int anti = a.reform_regime + a.overthrow_regime;
    if (a.opposition < r.revolution_opposition) a.verdict = "l'opposizione non raggiunge l'80% del potere";
    else if (anti * 1000 < a.opposition * r.anti_regime_share) a.verdict = "l'opposizione vuole cambiare il governo, non il regime";
    else if (a.fragmented) a.verdict = "l'opposizione è divisa in gruppi incompatibili";
    else if (!a.capable) a.verdict = "l'opposizione domina ma non è organizzata né mobilitata";
    else {
        a.revolutionary = true;
        a.verdict = "opposizione dominante, contraria al regime, coesa e organizzata";
    }
    return a;
}

// --- uprisings --------------------------------------------------------------------------------------

ActionResult start_uprising(GameState& s, const PoliticsRules& r, const std::string& tag, const std::vector<std::string>& factions, const std::string& goal) {
    auto it = s.polities.find(tag);
    if (it == s.polities.end()) return {false, "nessuno Stato"};
    Polity& p = it->second;
    if (p.revolution.active) return {false, "una rivolta è già in corso"};
    // Means: the men the rebel factions' families can raise, and the soldiers who would follow
    // them; never more than a share of the state's own forces plus those levies.
    int wealth = 0, army_share = 0;
    for (const std::string& f : factions) {
        const Faction* fac = faction_of(p, f);
        if (!fac) continue;
        wealth += wealth_of(s, p, f);
        army_share += fac->army_influence * fac->power / 1000;
    }
    const int men = army_men(s, tag);
    const int levies = wealth * r.rebel_men_per_wealth / 10;
    const int soldiers = men * std::min(1000, army_share) / 1000 * std::max(0, 1000 - p.army_loyalty) / 1000;
    const int rebels = std::min(levies + soldiers, (men + levies) * r.rebel_men_max_share / 1000);
    if (rebels < 500) {
        for (const std::string& f : factions)
            if (Faction* fac = faction_mut(p, f)) fac->mobilization /= 2;
        note(s, p, "politics", nation_name(s, tag) + ": rivolta senza mezzi, si spegne prima di cominciare");
        return {false, "rivolta senza mezzi: le fazioni non hanno uomini né soldati"};
    }
    Revolution& v = p.revolution;
    v.active = true;
    v.goal = goal;
    v.factions = factions;
    v.since = s.today;
    v.months = 0;
    Rng rng = stream(s, tag, "uprising");
    v.duration = rng.range(r.revolt_months_min, r.revolt_months_max);
    v.rebels = rebels;
    v.loyal = men - soldiers;
    v.civil_war = false;
    // The soldiers who follow the rebels leave their regiments.
    if (soldiers > 0 && men > 0)
        for (auto& [id, a] : s.armies)
            if (a.owner == tag)
                for (Regiment& reg : a.regiments) reg.men -= static_cast<int>(static_cast<std::int64_t>(reg.men) * soldiers / men);
    std::string names;
    for (const std::string& f : factions)
        if (const Faction* fac = faction_of(p, f)) names += (names.empty() ? "" : ", ") + fac->name;
    const char* what = goal == "overthrow_regime" ? "rivoluzione" : goal == "reform_regime" ? "rivolta per le riforme" : "rivolta contro il governo";
    p.crisis = {std::max(p.crisis.level, goal == "change_government" ? 2 : 3), what, names, s.today};
    note(s, p, "revolution", nation_name(s, tag) + ": " + what + " di " + names + " (" + std::to_string(rebels) + " uomini contro " + std::to_string(v.loyal) + ")");
    return {true, ""};
}

void change_regime(GameState& s, const PoliticsRules& r, const DynastyRules& d, const std::string& tag, const std::string& regime, const std::string& why) {
    auto it = s.polities.find(tag);
    const RegimeRule* reg = r.regime(regime);
    if (it == s.polities.end() || !reg) return;
    Polity& p = it->second;
    const std::string before = p.regime;
    p.regime = regime;
    Ctx x(s, r, d, p, *reg);
    Rng rng = stream(s, tag, "regime");
    build_factions(x, rng, true);
    build_bodies(x);
    enrol_ruler(x);
    update_power(x);
    for (PoliticalBody& b : p.bodies)
        if (b.selection == "apportioned" || b.selection == "elected")
            if (const BodyRule* br = body_rule(*reg, b.id)) apportion(x, b, *br, rng);
    fill_office_bodies(x, rng);
    update_power(x);
    pick_leaders(x);
    p.government.formed = 0;
    form_government(x, rng);
    p.legitimacy = 450;
    note(s, p, "regime_change", nation_name(s, tag) + ": da " + r.regime(before)->name + " a " + reg->name + " (" + why + ")");
    // Phase 3.1: the same state under a new government; recorded once, structured.
    PoliticalEvent e;
    e.state = tag;
    e.kind = "regime";
    e.government_before = s.identities[tag].government;
    e.government_after = open_government(s, tag, why);
    e.regime_before = before;
    e.regime_after = regime;
    e.cause = why;
    e.consequences = {"istituzioni rifatte: " + reg->name, "legittimità del regime a 450 millesimi"};
    record_political_event(s, std::move(e));
}

namespace {

// The court's head after a deposition or a change of regime: the winner's leader
// (generated, never historical); in a republic no ruler at all.
void set_head(GameState& s, const std::string& tag, std::uint64_t who, const std::string& title, bool republic) {
    Court& court = s.courts[tag];
    // Phase 3.1: who held power and of which house, for the record below.
    const std::uint64_t ruler_before = court.ruler;
    const std::string dynasty_before = s.characters.count(court.ruler) ? s.characters.at(court.ruler).dynasty : std::string();
    if (auto old = s.characters.find(court.ruler); old != s.characters.end() && old->second.alive() && old->first != who) {
        if (auto pp = s.political.find(old->first); pp != s.political.end()) pp->second.exiled = true;
        old->second.note += "; deposto il " + format_it(s.date());
    }
    court.heir = 0;
    court.reign_start = s.today;
    for (world::Nation& n : s.campaign.nations) {
        if (n.tag != tag) continue;
        if (republic || who == 0) {
            court.ruler = 0;
            court.law = "elective";
            n.head = world::RulerInfo{};
            n.ruler.clear();
            n.government_kind = "collective";
            n.government_office = title;
            n.government_note = "Governo nato da una rivoluzione nella partita (personaggi generati).";
        } else {
            court.ruler = who;
            court.law = "male_preference";
            court.title = title;
            world::RulerInfo h;
            h.name = s.characters.at(who).name;
            h.title = title;
            h.reign_start = format_iso(s.date()).substr(0, 4);
            h.status = "generated";
            h.notes = "salito al potere nella partita: personaggio generato, non storico";
            n.head = h;
            n.ruler = h.name;
            n.government_kind.clear();
        }
        s.changes.heads = true;
    }
    // Phase 3.1: a new head is a new government of the same state; the house's claim is set again by the rules
    // (statehood: "usurper") the next time it is read. Recorded once, structured.
    court.dynastic_legitimacy = -1;
    PoliticalEvent e;
    e.state = tag;
    e.kind = "government";
    e.government_before = s.identities[tag].government;
    e.government_after = open_government(s, tag, republic || who == 0 ? "governo collettivo dopo la deposizione" : "nuovo capo: " + title);
    e.ruler_before = ruler_before;
    e.ruler_after = court.ruler;
    e.dynasty_before = dynasty_before;
    e.dynasty_after = s.characters.count(court.ruler) ? s.characters.at(court.ruler).dynasty : std::string();
    e.cause = republic || who == 0 ? "deposizione del sovrano, governo collettivo" : "deposizione del sovrano";
    if (ruler_before != 0) e.consequences.push_back("il sovrano precedente perde il trono");
    if (e.dynasty_before != e.dynasty_after) e.consequences.push_back("cambia la casa al potere");
    record_political_event(s, std::move(e));
}

}  // namespace

// Phase 3.1: the same, for the changes of regime of sim/statehood.cpp.
void install_head(GameState& s, const std::string& tag, std::uint64_t who, const std::string& title, bool republic) { set_head(s, tag, who, title, republic); }

namespace {

// What happens to each person when an uprising ends: by side, conduct and temper.
void judge_people(GameState& s, Polity& p, const std::vector<std::string>& rebels, bool rebels_won, Rng& rng) {
    for (auto& [id, pp] : s.political) {
        if (pp.polity != p.tag || !alive_free(s, id)) continue;
        const bool rebel = std::find(rebels.begin(), rebels.end(), pp.faction) != rebels.end();
        const Character& c = s.characters.at(id);
        const bool turncoat = has_trait(c, "opportunista") || (pp.ambition > 70 && pp.loyalty < 40);
        if (rebel == rebels_won) {
            pp.prestige = std::min(1000, pp.prestige + 120);  // on the winning side
            continue;
        }
        if (turncoat) {
            // Changes side for his interest: joins the winners' largest faction.
            std::string to;
            int power = -1;
            for (const Faction& f : p.factions)
                if ((std::find(rebels.begin(), rebels.end(), f.id) != rebels.end()) == rebels_won && f.power > power) {
                    power = f.power;
                    to = f.id;
                }
            if (!to.empty()) pp.faction = to;
            continue;
        }
        // A loyal man on the losing side who held an office or led a faction pays for it.
        const bool prominent = !pp.office.empty() || std::any_of(p.factions.begin(), p.factions.end(), [&](const Faction& f) { return f.leader == id; });
        if (!prominent || pp.loyalty > 85) continue;
        if (rng.range(0, 999) < 250) {
            s.characters.at(id).death = s.today;
            s.characters.at(id).note += "; giustiziato il " + format_it(s.date());
        } else {
            exile(s, id, p);
        }
        if (auto fam = s.families.find(c.dynasty); fam != s.families.end()) {
            fam->second.influence = fam->second.influence * 6 / 10;
            fam->second.prestige = fam->second.prestige * 7 / 10;
        }
    }
}

}  // namespace

void resolve_uprising(GameState& s, const PoliticsRules& r, const DynastyRules& d, const std::string& tag) {
    auto it = s.polities.find(tag);
    if (it == s.polities.end() || !it->second.revolution.active) return;
    Polity& p = it->second;
    Revolution& v = p.revolution;
    Rng rng = stream(s, tag, "outcome");
    const RegimeRule& reg = *r.regime(p.regime);
    const double ratio = static_cast<double>(v.rebels) / std::max(1, v.loyal);
    const bool monarchy = s.courts.count(tag) && court_ruler(s, tag) != nullptr;
    const std::vector<std::string> rebels = v.factions;
    std::string outcome;
    if (ratio < 0.6) {
        outcome = "repressione";
        for (const std::string& f : rebels)
            if (Faction* fac = faction_mut(p, f)) {
                fac->mobilization = 0;
                fac->organization /= 3;
                fac->repression += 300;
            }
        judge_people(s, p, rebels, false, rng);
        p.legitimacy = std::min(1000, p.legitimacy + 40);
    } else if (ratio < 1.2 && !v.civil_war && v.goal != "change_government") {
        // Evenly matched: it becomes a civil war, longer and costlier, then is decided.
        v.civil_war = true;
        v.duration += rng.range(6, 18);
        note(s, p, "revolution", nation_name(s, tag) + ": le forze si equivalgono, è guerra civile");
        return;
    } else if (ratio < 1.2) {
        // A reform that leads to the same regime is no reform: the outcome is a new government.
        const bool reformable = !reg.reform_to.empty() && reg.reform_to != p.regime;
        outcome = v.goal == "reform_regime" && reformable ? "compromesso costituzionale" : "cambio di governo";
        for (const std::string& f : rebels)
            if (Faction* fac = faction_mut(p, f)) fac->concessions += 250;
        if (outcome == "compromesso costituzionale") change_regime(s, r, d, tag, reg.reform_to, "compromesso dopo la rivolta");
    } else {
        judge_people(s, p, rebels, true, rng);
        if (v.goal == "change_government") outcome = "cambio di governo";
        else if (v.goal == "reform_regime") outcome = reg.reform_to.empty() || reg.reform_to == p.regime ? "cambio di governo" : "trasformazione delle istituzioni";
        // Overthrowing a regime that would come back the same (a sultanate, a khanate, an
        // empire of officials) is a change of dynasty: the winners' leader takes the throne.
        else if (reg.overthrow_to.empty() || reg.overthrow_to == p.regime) outcome = monarchy ? "cambio di dinastia" : "cambio di governo";
        else outcome = monarchy && ratio < 2.0 ? "deposizione del sovrano" : "vittoria rivoluzionaria";
        // The winners' leader.
        std::uint64_t leader = 0;
        int power = -1;
        for (const std::string& f : rebels)
            if (const Faction* fac = faction_of(p, f); fac && fac->power > power && fac->leader && alive_free(s, fac->leader)) {
                power = fac->power;
                leader = fac->leader;
            }
        if (outcome == "trasformazione delle istituzioni") change_regime(s, r, d, tag, reg.reform_to, "vittoria della rivolta per le riforme");
        else if ((outcome == "deposizione del sovrano" || outcome == "cambio di dinastia") && leader)
            set_head(s, tag, leader, s.courts[tag].title.empty() ? "sovrano" : s.courts[tag].title, false);
        else if (outcome == "vittoria rivoluzionaria" && !reg.overthrow_to.empty()) {
            const RegimeRule* next = r.regime(reg.overthrow_to);
            const bool republic = next && next->coalitions;
            set_head(s, tag, republic ? 0 : leader, republic ? next->name : "signore", republic);
            change_regime(s, r, d, tag, reg.overthrow_to, "vittoria rivoluzionaria");
        }
    }
    Polity& q = s.polities.at(tag);  // change_regime keeps the same entry
    q.revolution.active = false;
    q.revolution.civil_war = false;
    q.revolution.outcome = outcome;
    q.revolution.ended = s.today;
    q.crisis = {};
    q.reforms_blocked = false;
    for (Faction& f : q.factions) f.mobilization = std::min(f.mobilization, 200);
    Ctx x(s, r, d, q, *r.regime(q.regime));
    Rng rr = stream(s, tag, "after");
    fill_office_bodies(x, rr);
    pick_leaders(x);
    q.government.formed = 0;
    form_government(x, rr, outcome == "cambio di governo" ? std::vector<std::string>{} : std::vector<std::string>{});
    note(s, q, "revolution", nation_name(s, tag) + ": fine della crisi — " + outcome);
    // Phase 3.1: a change of government that is not a change of regime or of head (those record their own) is a new
    // government of the same state.
    if (outcome == "cambio di governo") {
        PoliticalEvent e;
        e.state = tag;
        e.kind = "government";
        e.government_before = s.identities[tag].government;
        e.government_after = open_government(s, tag, "cambio di governo dopo la rivolta");
        e.regime_before = e.regime_after = q.regime;
        e.cause = "rivolta conclusa con un cambio di governo";
        e.consequences = {"nuova coalizione di governo"};
        record_political_event(s, std::move(e));
    }
}

void replace_government(GameState& s, const PoliticsRules& r, const DynastyRules& d, const std::string& tag, const std::string& why) {
    auto it = s.polities.find(tag);
    if (it == s.polities.end()) return;
    Polity& p = it->second;
    const RegimeRule* reg = r.regime(p.regime);
    if (!reg) return;
    Ctx x(s, r, d, p, *reg);
    Rng rng = stream(s, tag, "government");
    pick_leaders(x);
    p.government.formed = 0;
    form_government(x, rng);
    note(s, p, "government", nation_name(s, tag) + ": nuovo governo (" + why + ")");
    PoliticalEvent e;
    e.state = tag;
    e.kind = "government";
    e.government_before = s.identities[tag].government;
    e.government_after = open_government(s, tag, why);
    e.regime_before = e.regime_after = p.regime;
    e.cause = why;
    e.consequences = {"nuova coalizione di governo; regime, sovrano e territorio invariati"};
    record_political_event(s, std::move(e));
}

// --- monthly ---------------------------------------------------------------------------------------

namespace {

void hold_election(Ctx& x, Rng& rng) {
    for (PoliticalBody& b : x.p.bodies)
        if (b.selection == "elected")
            if (const BodyRule* br = body_rule(x.reg, b.id)) apportion(x, b, *br, rng);
    note(x.s, x.p, "politics", nation_name(x.s, x.p.tag) + ": elezioni");
}

// A magistracy with a term: its head is chosen again by its council, faction
// blocs ranking the candidates by policy distance (ElectoralSim's Condorcet winner,
// otherwise the plurality of first preferences).
void rotate_head(Ctx& x, Rng& rng) {
    PoliticalBody* sig = nullptr;
    for (PoliticalBody& b : x.p.bodies)
        if (b.kind == "magistracy") sig = &b;
    if (!sig || sig->seats.empty() || x.p.head_term <= 0) return;
    Seat& head = sig->seats.front();
    const auto pp = x.s.political.find(head.holder);
    const int months = pp == x.s.political.end() ? 999 : (x.s.today - pp->second.appointed) * 12 / 365;
    if (head.holder != 0 && alive_free(x.s, head.holder) && months < x.p.head_term) return;
    const BodyRule* br = body_rule(x.reg, sig->id);
    if (!br || br->offices.empty()) return;
    // Candidates: one per eligible faction, its best man not already the head.
    std::vector<std::uint64_t> cand;
    std::vector<std::string> cand_faction;
    std::set<std::uint64_t> excluded{head.holder};
    for (const std::string& f : br->offices.front().factions) {
        const std::uint64_t who = best_candidate(x, {f}, "head", excluded, rng);
        if (who == 0) continue;
        cand.push_back(who);
        cand_faction.push_back(f);
        excluded.insert(who);
    }
    if (cand.empty()) return;
    const PoliticalBody* elector = body_mut(x.p, br->elector);
    std::vector<electoral::Ballot> ballots;
    for (const Faction& f : x.p.factions) {
        std::int64_t weight = 0;
        if (elector)
            for (const Seat& st : elector->seats) weight += st.holder != 0 && st.faction == f.id ? 1 : 0;
        if (weight == 0) continue;
        std::vector<int> order(cand.size());
        std::iota(order.begin(), order.end(), 0);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            const Faction* fa = faction_of(x.p, cand_faction[static_cast<std::size_t>(a)]);
            const Faction* fb = faction_of(x.p, cand_faction[static_cast<std::size_t>(b)]);
            const int da = fa ? std::abs(fa->centralization - f.centralization) + std::abs(fa->tradition - f.tradition) : 9999;
            const int db = fb ? std::abs(fb->centralization - f.centralization) + std::abs(fb->tradition - f.tradition) : 9999;
            return da < db;
        });
        ballots.push_back({weight, order});
    }
    const auto c = electoral::condorcet_winner(ballots, static_cast<int>(cand.size()));
    const int winner = c ? *c : electoral::plurality_winner(ballots, static_cast<int>(cand.size()));
    if (winner < 0) return;
    seat(x, *sig, head, cand[static_cast<std::size_t>(winner)]);
    note(x.s, x.p, "politics", nation_name(x.s, x.p.tag) + ": " + head.title + " eletto " + x.s.characters.at(head.holder).name);
}

// What a ruler (or the AI of a council) does about a crisis of government.
void ai_negotiate(Ctx& x, Rng& rng) {
    if (x.p.tag == x.s.player) return;  // the player decides for his own state
    const Faction* worst = nullptr;
    for (const Faction& f : x.p.factions)
        if (!f.in_government && !f.excluded && f.support_government < x.r.support_ok && (!worst || f.power > worst->power)) worst = &f;
    if (!worst) {
        for (const Faction& f : x.p.factions)
            if (!f.excluded && f.support_government < x.r.support_ok && (!worst || f.power > worst->power)) worst = &f;
    }
    if (!worst) return;
    if (x.reg.coalitions) {
        std::vector<std::string> unwilling;
        for (const Faction& f : x.p.factions)
            if (f.support_government < 300) unwilling.push_back(f.id);
        if (form_government(x, rng, unwilling)) {
            note(x.s, x.p, "politics", nation_name(x.s, x.p.tag) + ": nuova coalizione di governo");
            return;
        }
        if (x.reg.elections) {
            hold_election(x, rng);
            form_government(x, rng);
            return;
        }
    }
    if (worst->concessions < 100 && rng.range(0, 999) < 500) {
        (void)political_action(x.s, x.r, x.d, x.p.tag, "concede:" + worst->id);
    } else {
        (void)political_action(x.s, x.r, x.d, x.p.tag, "appoint:" + worst->id);
    }
}

void month_uprising(Ctx& x, Rng& rng) {
    Revolution& v = x.p.revolution;
    if (!v.active) return;
    ++v.months;
    desert(x.s, x.r, x.p);
    if (auto c = x.s.countries.find(x.p.tag); c != x.s.countries.end() && v.civil_war) {
        const Money lost = c->second.treasury > 0 ? c->second.treasury * x.r.civil_war_treasury_monthly / 1000 : 0;
        c->second.treasury -= lost;
        trace_treasury(x.s, c->second, "civil_war", -lost);
    }
    // Fighting: both sides lose men, the weaker more.
    const int fight = std::min(v.rebels, v.loyal) / 30;
    v.rebels = std::max(0, v.rebels - fight * (v.rebels < v.loyal ? 2 : 1) - rng.range(0, fight + 1));
    v.loyal = std::max(0, v.loyal - fight * (v.loyal < v.rebels ? 2 : 1) - rng.range(0, fight + 1));
    const bool collapsed = v.rebels * 10 < v.loyal * 3 || v.loyal * 10 < v.rebels * 3;
    if (v.months >= v.duration || collapsed) resolve_uprising(x.s, x.r, x.d, x.p.tag);
}

void effects(Ctx& x) {
    const int level = std::clamp(x.p.crisis.level, 0, 3);
    x.p.tax_permille = std::clamp(1000 + x.p.centralization * x.r.tax_per_centralization / 1000 - x.r.tax_crisis[static_cast<std::size_t>(level)], x.r.tax_min, x.r.tax_max);
    x.p.reforms_blocked = level >= 1;
    if (auto c = x.s.countries.find(x.p.tag); c != x.s.countries.end()) c->second.stability = std::clamp<std::int64_t>(c->second.stability + x.r.stability_crisis[static_cast<std::size_t>(level)], -3000, 3000);
}

}  // namespace

namespace {
void month_of(GameState& s, const PoliticsRules& r, const DynastyRules& d, const std::string& tag, const PolityIndex* index);
void year_of_state(GameState& s, const PoliticsRules& r, const DynastyRules& d, const std::string& tag, const PolityIndex* index);
}  // namespace

void politics_month(GameState& s, const PoliticsRules& r, const DynastyRules& d, const std::string& tag) { month_of(s, r, d, tag, nullptr); }
void politics_year(GameState& s, const PoliticsRules& r, const DynastyRules& d, const std::string& tag) { year_of_state(s, r, d, tag, nullptr); }

namespace {
void month_of(GameState& s, const PoliticsRules& r, const DynastyRules& d, const std::string& tag, const PolityIndex* index) {
    auto it = s.polities.find(tag);
    if (it == s.polities.end()) return;
    Polity& p = it->second;
    const RegimeRule* reg = r.regime(p.regime);
    if (!reg) return;
    Ctx x(s, r, d, p, *reg, index);
    Rng rng = stream(s, tag, "month");
    p.war_months = std::clamp(p.war_months + (at_war_any(s, tag) ? 1 : -1), 0, 12);
    enrol_ruler(x);
    fill_office_bodies(x, rng);  // seats of the dead and the exiled
    if (p.head_term > 0) rotate_head(x, rng);
    update_power(x);
    pick_leaders(x);
    grievances(x, rng);
    update_support(x);
    // Elections where the regime has them.
    if (reg->elections && reg->election_years > 0)
        for (const PoliticalBody& b : p.bodies)
            if (b.selection == "elected" && s.today - b.last_election >= static_cast<int>(kYear * reg->election_years)) {
                hold_election(x, rng);
                form_government(x, rng);
                break;
            }
    // A coalition may lose a member (ElectoralSim's collapse probability).
    if (reg->coalitions && p.government.coalition.size() > 1) {
        const int months = (s.today - p.government.formed) * 12 / 365;
        const double prob = electoral::collapse_probability(months, p.government.strain / 1000.0, p.government.stability / 1000.0, 0.05, 60);
        if (rng.uniform() < prob) {
            Faction* weakest = nullptr;
            for (Faction& f : p.factions)
                if (f.in_government && (!weakest || f.support_government < weakest->support_government)) weakest = &f;
            if (weakest && weakest->support_government < 550) {
                weakest->in_government = false;
                p.government.coalition.erase(std::remove(p.government.coalition.begin(), p.government.coalition.end(), weakest->id), p.government.coalition.end());
                note(s, p, "politics", nation_name(s, tag) + ": " + weakest->name + " lascia la coalizione di governo");
            }
        }
    }
    p.government.support = government_support(p, r, reg->coalitions);
    // Legitimacy follows the support of the realm and the time without crises.
    int regime_support = 0;
    for (const Faction& f : p.factions) regime_support += f.power * f.support_regime / 1000;
    p.legitimacy += (regime_support - p.legitimacy) / 12;
    // --- the three levels
    const OppositionAnalysis a = analyse_opposition(s, r, tag);
    int control = 0;
    for (const Faction& f : p.factions)
        if (f.support_regime >= r.regime_ok) control += f.power;
    int level = 0;
    std::string kind, text;
    if (p.government.support < r.majority) {
        level = 1;
        kind = reg->coalitions ? "crisi di governo" : "crisi a corte";
        text = "il governo non ha la maggioranza (" + std::to_string(p.government.support / 10) + "% del potere con sé)";
    }
    if (control < r.control_lost) {
        level = 2;
        kind = "perdita del controllo";
        text = "solo il " + std::to_string(control / 10) + "% del potere sostiene il regime";
    }
    const bool cooled = p.revolution.ended == 0 || s.today - p.revolution.ended >= static_cast<int>(kYear * r.cooldown_years);
    if (a.revolutionary && cooled) {
        level = 3;
        kind = "crisi rivoluzionaria";
        text = a.verdict;
    }
    if (p.revolution.active) level = std::max(level, p.crisis.level);
    if (level != p.crisis.level && !p.revolution.active) {
        if (level > 0) note(s, p, "political_crisis", nation_name(s, tag) + ": " + kind + " — " + text);
        else if (p.crisis.level > 0) note(s, p, "politics", nation_name(s, tag) + ": la crisi si chiude");
        p.crisis = {level, kind, text, s.today};
    }
    if (level == 1) ai_negotiate(x, rng);
    // Level 2: plots, coups and revolts of the factions that want the regime gone.
    if (!p.revolution.active && level >= 2) {
        for (const Faction& f : p.factions) {
            if (f.goal == "keep" || f.organization < r.organization_min || f.mobilization < r.mobilization_min) continue;
            if (f.kind == "military" && p.army_loyalty < r.army_deserts && rng.range(0, 999) < 150) {
                // A coup: the officers move; they succeed if the army does not defend the regime.
                const bool success = rng.range(0, 999) >= p.army_loyalty;
                if (success && f.leader) {
                    note(s, p, "coup", nation_name(s, tag) + ": colpo di Stato di " + f.name);
                    if (s.courts.count(tag) && court_ruler(s, tag)) set_head(s, tag, f.leader, s.courts[tag].title.empty() ? "sovrano" : s.courts[tag].title, false);
                    Faction* fm = faction_mut(p, f.id);
                    fm->concessions += 300;
                    form_government(x, rng);
                } else {
                    note(s, p, "coup", nation_name(s, tag) + ": fallisce il colpo di Stato di " + f.name);
                    Faction* fm = faction_mut(p, f.id);
                    fm->repression += 250;
                    fm->organization /= 3;
                }
                break;
            }
            if (rng.range(0, 999) < 120) {
                (void)start_uprising(s, r, tag, {f.id}, f.goal);
                break;
            }
        }
    }
    // Level 3: the revolutionary crisis may become a revolution of the whole opposition.
    if (!p.revolution.active && level == 3 && rng.range(0, 999) < 250) {
        std::vector<std::string> rebels;
        for (const Faction& f : p.factions)
            if (f.support_government < r.support_ok && f.goal != "keep" && f.goal != "change_government") rebels.push_back(f.id);
        if (!rebels.empty()) (void)start_uprising(s, r, tag, rebels, a.overthrow_regime >= a.reform_regime ? "overthrow_regime" : "reform_regime");
    }
    month_uprising(x, rng);
    effects(x);
}
}  // namespace

// --- yearly --------------------------------------------------------------------------------------

namespace {
void year_of_state(GameState& s, const PoliticsRules& r, const DynastyRules& d, const std::string& tag, const PolityIndex* index) {
    auto it = s.polities.find(tag);
    if (it == s.polities.end()) return;
    Polity& p = it->second;
    const RegimeRule* reg = r.regime(p.regime);
    if (!reg) return;
    Ctx x(s, r, d, p, *reg, index);
    Rng rng = stream(s, tag, "year");
    const Character* ruler = court_ruler(s, tag);
    // Deaths of the generated political class (documented rulers end as the dataset says).
    std::vector<std::uint64_t> people;
    for (const std::uint64_t id : x.people)
        if (alive_free(s, id) && !s.characters.at(id).historical && (!ruler || ruler->id != id)) people.push_back(id);
    for (const std::uint64_t id : people) {
        const int age = age_of_c(s, s.characters.at(id));
        int chance = 0;
        for (const auto& [upto, permille] : r.mortality)
            if (age <= upto) {
                chance = permille;
                break;
            }
        if (rng.range(0, 999) < chance) {
            s.characters.at(id).death = s.today;
            for (PoliticalBody& b : p.bodies)
                for (Seat& st : b.seats)
                    if (st.holder == id) st.holder = 0;
        }
    }
    // Families: offices bring influence and prestige, wealth follows rank; births keep lines alive.
    for (auto& [fid, f] : s.families) {
        if (f.polity != tag || f.extinct) continue;
        int offices = 0;
        std::vector<std::uint64_t> living = members_of_family(x, fid);
        for (const std::uint64_t id : living)
            if (!s.political.at(id).office.empty()) ++offices;
        f.influence = std::clamp(f.influence * 85 / 100 + offices * 60 + f.prestige / 20 + f.wealth / 30, 0, 1000);
        f.prestige = std::clamp(f.prestige * 95 / 100 + offices * 20, 0, 1000);
        f.wealth = std::clamp(f.wealth + (f.rank == "burgher" || f.rank == "patrician" ? 25 : f.rank == "noble" ? 12 : 6) - f.wealth / 25 + rng.range(-20, 20), 0, 1000);
        if (living.empty()) {
            f.extinct = true;
            note(s, p, "politics", nation_name(s, tag) + ": si estingue la famiglia " + s.dynasties.at(fid).name);
            continue;
        }
        if (static_cast<int>(living.size()) < kMaxFamilyMembers && f.rank != "clerical") {
            // A child of a married man of the family in age to have one.
            for (const std::uint64_t id : living) {
                const Character& c = s.characters.at(id);
                const int age = age_of_c(s, c);
                if (c.sex == 'm' && age >= 20 && age <= 55 && rng.range(0, 999) < 180) {
                    make_person(x, fid, rng.range(0, 999) < 480 ? 'f' : 'm', 0, id, rng);
                    break;
                }
            }
        }
    }
    // A faction left with fewer families than its regime has sees new ones rise from its ranks.
    for (const Faction& fac : p.factions) {
        const FactionRule* fr = reg->faction(fac.id);
        if (!fr || fr->families == 0 || static_cast<int>(families_of(x, fac.id).size()) >= fr->families) continue;
        const std::string fam = make_family(x, fac.id, fr->rank, rng, true);
        const int head_age = rng.range(34, 52);
        const std::uint64_t head = make_person(x, fam, 'm', head_age, 0, rng);
        make_person(x, fam, 'm', head_age - rng.range(18, 30), head, rng);
        note(s, p, "politics", nation_name(s, tag) + ": emerge la famiglia " + s.dynasties.at(fam).name + " (" + fac.name + ")");
    }
    // Rivalries and marriages between houses of the state.
    std::vector<std::string> fams;
    for (const auto& [fid, f] : s.families)
        if (f.polity == tag && !f.extinct) fams.push_back(fid);
    if (fams.size() >= 2) {
        const std::string& a = fams[static_cast<std::size_t>(rng.range(0, static_cast<int>(fams.size()) - 1))];
        const std::string& b = fams[static_cast<std::size_t>(rng.range(0, static_cast<int>(fams.size()) - 1))];
        PoliticalFamily& fa = s.families.at(a);
        PoliticalFamily& fb = s.families.at(b);
        if (a != b && std::find(fa.allies.begin(), fa.allies.end(), b) == fa.allies.end() && std::find(fa.rivals.begin(), fa.rivals.end(), b) == fa.rivals.end()) {
            if (fa.faction == fb.faction || rng.range(0, 999) < 300) {
                fa.allies.push_back(b);
                fb.allies.push_back(a);
                fa.influence = std::min(1000, fa.influence + 20);
                fb.influence = std::min(1000, fb.influence + 20);
                note(s, p, "politics", nation_name(s, tag) + ": matrimonio tra le famiglie " + s.dynasties.at(a).name + " e " + s.dynasties.at(b).name);
            } else {
                fa.rivals.push_back(b);
                fb.rivals.push_back(a);
            }
        }
    }
    // The society moves with the state of the country, and with it the factions' power.
    update_society(s, r, tag);
    // The centre grows where a monarchy is stable, the estates resist; in time an absolute monarchy.
    if (!p.reforms_blocked && p.crisis.level == 0 && (p.regime == "feudal_monarchy" || p.regime == "absolute_monarchy" || p.regime == "sultanate"))
        p.centralization = std::min(1000, p.centralization + 15);
    if (!reg->centralize_to.empty() && reg->centralize_to != p.regime && p.centralization >= 600 && year_of(s) >= 1550 && p.crisis.level == 0)
        change_regime(s, r, d, tag, reg->centralize_to, "accentramento del potere");
}
}  // namespace

// --- society -----------------------------------------------------------------------------------------

SocietyDrivers society_drivers(const GameState& s, const PoliticsRules& r, const std::string& tag) {
    SocietyDrivers d;
    const world::Nation* n = s.campaign.nation(tag);
    std::int64_t total = 0, urban = 0, coastal = 0, capital = 0;
    int held = 0;
    for (const auto& [id, ps] : s.campaign.provinces) {
        if (ps.owner != tag) continue;
        ++held;
        const auto pe = s.provinces.find(id);
        const int dev = pe == s.provinces.end() ? 3 : pe->second.development;
        total += dev;
        if (dev >= r.urban_development || (n && n->capital == id)) urban += dev;
        if (pe != s.provinces.end() && pe->second.coastal) coastal += dev;
        if (n && n->capital == id) capital += dev;
    }
    const auto share = [&](std::int64_t v) { return total > 0 ? static_cast<int>(v * 1000 / total) : 0; };
    const Polity* p = polity_of(s, tag);
    const int war = p ? std::clamp(p->war_months * 1000 / 12, 0, 1000) : 0;
    const auto c = s.countries.find(tag);
    const std::int64_t yearly = c == s.countries.end() ? 0 : std::max<std::int64_t>(1, c->second.last_month.income() * 12);
    d.values["rural"] = 1000 - share(urban);
    d.values["urban"] = share(urban);
    d.values["coastal"] = share(coastal);
    d.values["capital"] = share(capital);
    d.values["provinces"] = std::min(1000, held * 20);
    d.values["centralization"] = p ? std::max(0, p->centralization) : 0;
    d.values["war"] = war;
    d.values["peace"] = 1000 - war;
    d.values["army"] = total > 0 ? static_cast<int>(std::min<std::int64_t>(1000, army_men(s, tag) * 10 / total)) : 0;
    d.values["debt"] = c == s.countries.end() ? 0 : static_cast<int>(std::min<std::int64_t>(1000, to_account(s, tag, c->second.debt()) * 1000 / yearly));
    return d;
}

std::vector<int> society_targets(const PoliticsRules& r, const SocietyDrivers& d) {
    std::vector<std::int64_t> score;
    for (const SocialGroupRule& g : r.society) {
        std::int64_t v = g.base;
        for (const auto& [k, w] : g.drivers)
            if (const auto it = d.values.find(k); it != d.values.end()) v += static_cast<std::int64_t>(w) * it->second / 1000;
        score.push_back(std::max<std::int64_t>(1, v));
    }
    return electoral::hare_quota(score, 1000);
}

void update_society(GameState& s, const PoliticsRules& r, const std::string& tag) {
    auto it = s.polities.find(tag);
    if (it == s.polities.end() || r.society.empty()) return;
    Polity& p = it->second;
    const SocietyDrivers d = society_drivers(s, r, tag);
    const std::vector<int> target = society_targets(r, d);
    const bool fresh = p.society.size() != r.society.size();
    if (fresh) p.society.assign(r.society.size(), SocialGroup{});
    // A society changes slowly: a third of the way each year, shares kept a whole (largest remainder).
    std::vector<std::int64_t> moved;
    for (std::size_t i = 0; i < r.society.size(); ++i)
        moved.push_back(std::max<std::int64_t>(1, fresh ? target[i] : p.society[i].share * 3 + (target[i] - p.society[i].share)));
    const std::vector<int> next = electoral::hare_quota(moved, 1000);
    for (std::size_t i = 0; i < r.society.size(); ++i) {
        SocialGroup& g = p.society[i];
        g.id = r.society[i].id;
        const int before = g.share;
        g.share = next[i];
        if (fresh) g.baseline = g.share;
        g.trend = fresh ? 0 : g.share - before;
        // The driver that weighs most on the group now.
        int best = 0;
        g.cause.clear();
        for (const auto& [k, w] : r.society[i].drivers) {
            const int v = std::abs(w) * d.values.at(k) / 1000;
            if (v > best) {
                best = v;
                g.cause = r.driver_names.at(k);
            }
        }
    }
}

std::vector<std::pair<int, std::string>> support_reasons(const GameState& s, const PoliticsRules& r, const std::string& tag, const std::string& faction) {
    const Polity* p = polity_of(s, tag);
    if (!p) return {};
    const Faction* f = faction_of(*p, faction);
    if (!f) return {};
    std::vector<std::uint64_t> people;
    for (const auto& [id, pp] : s.political)
        if (pp.polity == tag) people.push_back(id);
    auto parts = support_parts(s, r, *p, *f, people, nullptr);
    std::stable_sort(parts.begin(), parts.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return parts;
}

void prune_political_dead(GameState& s, int years) {
    const int limit = s.today - static_cast<int>(kYear * years);
    std::vector<std::uint64_t> gone;
    for (const auto& [id, c] : s.characters) {
        if (c.alive() || c.historical || c.death > limit || !s.political.count(id) || !s.families.count(c.dynasty)) continue;
        bool in_court = false;
        for (const auto& [tag, court] : s.courts) in_court = in_court || court.ruler == id || court.heir == id;
        if (!in_court) gone.push_back(id);
    }
    if (gone.empty()) return;
    const std::set<std::uint64_t> set(gone.begin(), gone.end());
    for (auto& [id, c] : s.characters)
        if (set.count(c.father)) c.father = 0;  // the father is forgotten, the family stays
    for (auto& [tag, p] : s.polities)
        for (Faction& f : p.factions)
            if (set.count(f.leader)) f.leader = 0;
    for (const std::uint64_t id : gone) {
        s.characters.erase(id);
        s.political.erase(id);
    }
}

// --- decisions ----------------------------------------------------------------------------------------

std::vector<PoliticalDecision> political_decisions(const GameState& s, const PoliticsRules& r, const std::string& tag) {
    std::vector<PoliticalDecision> out;
    const Polity* p = polity_of(s, tag);
    if (!p) return out;
    const RegimeRule* reg = r.regime(p->regime);
    if (!reg) return out;
    // The most hostile factions first: a concession or a seat to them, repression of the mobilised.
    std::vector<const Faction*> order;
    for (const Faction& f : p->factions)
        if (f.kind != "crown") order.push_back(&f);
    std::stable_sort(order.begin(), order.end(), [](const Faction* a, const Faction* b) { return a->support_government < b->support_government; });
    for (std::size_t k = 0; k < order.size() && k < 2; ++k) {
        const Faction& f = *order[k];
        out.push_back({"concede:" + f.id, "Privilegi a " + f.name,
                       "sostegno di " + f.name + " +15%; il centro perde autorità (accentramento −5%) e con esso un po' di gettito", f.concessions < 150,
                       f.concessions >= 150 ? "ha già ricevuto concessioni di recente" : ""});
        out.push_back({"appoint:" + f.id, "Un incarico a " + f.name,
                       "un membro di " + f.name + " entra nel consiglio al posto di chi vi è più rappresentato; la sua fazione si offende", !f.excluded,
                       f.excluded ? "la fazione è esclusa dalle istituzioni" : ""});
    }
    const Faction* mob = nullptr;
    for (const Faction& f : p->factions)
        if (f.kind != "crown" && (!mob || f.mobilization > mob->mobilization)) mob = &f;
    if (mob)
        out.push_back({"repress:" + mob->id, "Reprimere " + mob->name,
                       "la mobilitazione di " + mob->name + " si spegne per un tempo, ma il risentimento cresce e la stabilità scende",
                       p->army_loyalty >= r.army_loyal && mob->mobilization > 100,
                       p->army_loyalty < r.army_loyal ? "l'esercito non è abbastanza fedele (" + std::to_string(p->army_loyalty / 10) + "%)" : "nessuna fazione è mobilitata"});
    out.push_back({"centralize", "Accentrare il potere", "gettito e autorità del centro crescono; nobiltà, clero e città perdono sostegno", !p->reforms_blocked,
                   p->reforms_blocked ? "le riforme sono bloccate dalla crisi" : ""});
    if (reg->elections)
        out.push_back({"elections", "Indire elezioni", "i seggi si ripartiscono secondo la forza attuale delle fazioni; poi un nuovo governo", true, ""});
    if (reg->coalitions) out.push_back({"coalition", "Cercare una nuova coalizione", "la coalizione connessa più coesa che abbia la maggioranza (ElectoralSim)", true, ""});
    return out;
}

ActionResult political_action(GameState& s, const PoliticsRules& r, const DynastyRules& d, const std::string& tag, const std::string& id) {
    auto it = s.polities.find(tag);
    if (it == s.polities.end()) return {false, "lo Stato non ha istituzioni politiche"};
    Polity& p = it->second;
    const RegimeRule* reg = r.regime(p.regime);
    if (!reg) return {false, "regime sconosciuto"};
    Ctx x(s, r, d, p, *reg);
    Rng rng = stream(s, tag, "action:" + id);
    const auto colon = id.find(':');
    const std::string verb = id.substr(0, colon), target = colon == std::string::npos ? std::string() : id.substr(colon + 1);
    Faction* f = target.empty() ? nullptr : faction_mut(p, target);
    if (verb == "concede") {
        if (!f) return {false, "fazione sconosciuta"};
        if (f->concessions >= 150) return {false, "ha già ricevuto concessioni di recente"};
        f->concessions += 300;
        f->support_government = std::min(1000, f->support_government + 150);
        p.centralization = std::max(-1000, p.centralization - 50);
        note(s, p, "politics", nation_name(s, tag) + ": privilegi concessi a " + f->name);
        return {true, ""};
    }
    if (verb == "appoint") {
        if (!f || f->excluded) return {false, f ? "la fazione è esclusa dalle istituzioni" : "fazione sconosciuta"};
        PoliticalBody* council = nullptr;
        for (PoliticalBody& b : p.bodies)
            if (b.kind == "council" && b.selection == "appointed") council = &b;
        if (!council || council->seats.empty()) return {false, "nessun consiglio di nomina"};
        // The seat of the most over-represented faction (never the crown's leader).
        std::map<std::string, int> held;
        for (const Seat& st : council->seats) ++held[st.faction];
        Seat* replace = nullptr;
        int excess = -100000;
        for (Seat& st : council->seats) {
            if (st.faction == f->id) continue;
            const Faction* of = faction_of(p, st.faction);
            const int e = held[st.faction] * 1000 / static_cast<int>(council->seats.size()) - (of ? of->power : 0);
            if (e > excess) {
                excess = e;
                replace = &st;
            }
        }
        if (!replace) return {false, "la fazione ha già tutti i seggi"};
        std::set<std::uint64_t> taken = seated(p);
        const std::uint64_t who = best_candidate(x, {f->id}, replace->office, taken, rng);
        if (who == 0) return {false, f->name + " non ha nessuno da nominare"};
        if (Faction* loser = faction_mut(p, replace->faction)) loser->support_government = std::max(0, loser->support_government - 60);
        const std::string old_name = replace->holder ? s.characters.at(replace->holder).name : std::string("nessuno");
        seat(x, *council, *replace, who);
        f->promises += 200;
        f->support_government = std::min(1000, f->support_government + 100);
        form_government(x, rng);
        note(s, p, "politics", nation_name(s, tag) + ": " + s.characters.at(who).name + " (" + f->name + ") nominato " + replace->title + " al posto di " + old_name);
        return {true, ""};
    }
    if (verb == "repress") {
        if (!f) return {false, "fazione sconosciuta"};
        if (p.army_loyalty < r.army_loyal) return {false, "l'esercito non è abbastanza fedele"};
        f->mobilization /= 4;
        f->organization /= 2;
        f->repression += 250;
        f->support_regime = std::max(0, f->support_regime - 80);
        if (auto c = s.countries.find(tag); c != s.countries.end()) c->second.stability = std::max<std::int64_t>(-3000, c->second.stability - 500);
        note(s, p, "politics", nation_name(s, tag) + ": repressione di " + f->name);
        return {true, ""};
    }
    if (verb == "centralize") {
        if (p.reforms_blocked) return {false, "le riforme sono bloccate dalla crisi"};
        p.centralization = std::min(1000, p.centralization + 100);
        for (Faction& g : p.factions)
            if (g.kind == "nobility" || g.kind == "clergy" || g.kind == "burghers" || g.kind == "rural") g.support_government = std::max(0, g.support_government - 120);
        note(s, p, "politics", nation_name(s, tag) + ": riforma accentratrice");
        return {true, ""};
    }
    if (verb == "elections") {
        if (!reg->elections) return {false, "il regime non prevede elezioni"};
        hold_election(x, rng);
        form_government(x, rng);
        return {true, ""};
    }
    if (verb == "coalition") {
        if (!reg->coalitions) return {false, "il regime non governa per coalizioni"};
        std::vector<std::string> unwilling;
        for (const Faction& g : p.factions)
            if (g.support_government < 300) unwilling.push_back(g.id);
        if (!form_government(x, rng, unwilling)) return {false, "nessuna coalizione ha la maggioranza"};
        note(s, p, "politics", nation_name(s, tag) + ": nuova coalizione di governo");
        return {true, ""};
    }
    return {false, "decisione sconosciuta"};
}

// --- install -------------------------------------------------------------------------------------------

void install_politics(Simulation& simulation, const PoliticsRules& rules, const DynastyRules& dynasty) {
    GameState& s = simulation.state();
    build_polities(s, rules, dynasty);
    simulation.add_system("politics", Phase::Monthly, [rules, dynasty](GameState& st, Rng&) {
        std::vector<std::string> tags;
        for (const auto& [tag, p] : st.polities) tags.push_back(tag);
        const auto index = index_all(st);
        static const PolityIndex empty;
        for (const std::string& tag : tags)
            if ((st.countries.empty() || st.countries.count(tag)) && !is_dissolved(st, tag)) {  // ED-3.3: a dissolved state has no politics
                const auto i = index.find(tag);
                month_of(st, rules, dynasty, tag, i == index.end() ? &empty : &i->second);
            }
    });
    simulation.add_system("politics_life", Phase::Yearly, [rules, dynasty](GameState& st, Rng&) {
        std::vector<std::string> tags;
        for (const auto& [tag, p] : st.polities) tags.push_back(tag);
        const auto index = index_all(st);
        static const PolityIndex empty;
        for (const std::string& tag : tags) {
            if (is_dissolved(st, tag)) continue;  // ED-3.3
            const auto i = index.find(tag);
            year_of_state(st, rules, dynasty, tag, i == index.end() ? &empty : &i->second);
        }
        prune_political_dead(st, 40);
    });
}

}  // namespace aeternum::sim

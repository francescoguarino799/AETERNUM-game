#include "sim/succession.hpp"
#include "sim/state_formation.hpp"

#include <algorithm>
#include <vector>

#include "sim/date.hpp"
#include "sim/diplomacy.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/random.hpp"
#include "sim/territory.hpp"

namespace aeternum::sim {

namespace {

const std::string& holder_of(const world::ProvinceState& p) { return p.controller.empty() ? p.owner : p.controller; }

std::string name_of(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

std::string person(const GameState& s, std::uint64_t id) {
    const auto c = s.characters.find(id);
    return c == s.characters.end() ? std::string("?") : c->second.name;
}

const SuccessionRules& rules_of(const GameState& s) {
    static const SuccessionRules defaults;
    return s.dynasty_rules ? s.dynasty_rules->succession : defaults;
}

bool individual_ruler(const GameState& s, const std::string& tag) {
    const auto court = s.courts.find(tag);
    if (court == s.courts.end() || court->second.ruler == 0) return false;
    const auto c = s.characters.find(court->second.ruler);
    return c != s.characters.end() && c->second.alive();
}

int legitimacy_of(const GameState& s, const std::string& tag) {
    const auto p = s.polities.find(tag);
    return p == s.polities.end() ? 600 : p->second.legitimacy;
}

void change_legitimacy(GameState& s, const std::string& tag, int by) {
    if (const auto p = s.polities.find(tag); p != s.polities.end()) p->second.legitimacy = std::clamp(p->second.legitimacy + by, 0, 1000);
}

// What the enemy holds of the realm, thousandths; and whether the capital is among it.
int occupied_share(const GameState& s, const std::string& tag, bool* capital_lost = nullptr) {
    std::int64_t land = 0, lost = 0;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != tag) continue;
        const auto pe = s.provinces.find(id);
        const int d = std::max(1, pe == s.provinces.end() ? 0 : pe->second.development);
        land += d;
        if (!p.controller.empty() && p.controller != tag) lost += d;
    }
    if (capital_lost) {
        const world::Nation* n = s.campaign.nation(tag);
        const world::ProvinceState* cap = n && !n->capital.empty() ? s.campaign.state(n->capital) : nullptr;
        *capital_lost = cap && cap->owner == tag && holder_of(*cap) != tag;
    }
    return land == 0 ? 0 : static_cast<int>(lost * 1000 / land);
}

// The worst it stands in any of its wars, 0..100: how badly the war is going, by land and capital only.
int worst_war(const GameState& s, const std::string& tag) {
    int worst = 0;
    for (const std::string& e : enemies_of(s, tag)) worst = std::max(worst, -war_score(s, tag, e));
    return worst;
}

void mirror(GameState& s, const std::string& tag) {
    const auto court = s.courts.find(tag);
    if (court == s.courts.end()) return;
    const auto c = s.characters.find(court->second.ruler);
    if (c == s.characters.end()) return;
    for (world::Nation& n : s.campaign.nations) {
        if (n.tag != tag) continue;
        n.ruler = c->second.name;
        n.head.name = c->second.name;
        n.head.sex = c->second.sex;
        n.head.title = court->second.title;
        n.head.status = c->second.historical ? n.head.status : "generated";
        s.changes.heads = true;
    }
}

}  // namespace

const CrownUnion* union_of(const GameState& s, const std::string& tag) {
    for (const CrownUnion& u : s.crown_unions)
        if (u.junior == tag) return &u;
    return nullptr;
}

bool same_ruler(const GameState& s, const std::string& a, const std::string& b) {
    const CrownUnion* x = union_of(s, a);
    const CrownUnion* y = union_of(s, b);
    return (x && x->senior == b) || (y && y->senior == a) || (x && y && x->senior == y->senior);
}

ActionResult can_unite_crowns(const GameState& s, const std::string& junior, const std::string& senior) {
    if (junior == senior) return {false, "serve un altro Stato"};
    if (!individual_ruler(s, senior)) return {false, name_of(s, senior) + " non ha un sovrano individuale che possa portare due corone"};
    const auto court = s.courts.find(junior);
    if (court == s.courts.end()) return {false, name_of(s, junior) + " non ha una corte"};
    if (court->second.law == "elective") return {false, "il trono di " + name_of(s, junior) + " è elettivo: non passa per unione"};
    if (s.courts.at(senior).law == "elective") return {false, "il trono di " + name_of(s, senior) + " è elettivo: la sua casa non può legarvi un altro regno"};
    if (union_of(s, senior)) return {false, name_of(s, senior) + " è già il minore di un'unione"};
    if (union_of(s, junior)) return {false, name_of(s, junior) + " è già in unione"};
    for (const CrownUnion& u : s.crown_unions)
        if (u.senior == junior) return {false, name_of(s, junior) + " guida già un'unione: prima va sciolta"};
    return {true, {}};
}

ActionResult unite_crowns(GameState& s, const std::string& junior, const std::string& senior, const std::string& kind, const std::string& why) {
    if (auto check = can_unite_crowns(s, junior, senior); !check.ok) return check;
    Court& court = s.courts.at(junior);
    const Court& top = s.courts.at(senior);
    // Who sat there lives, and remembers: a union is no death.
    if (court.ruler != 0 && court.ruler != top.ruler) {
        if (const auto c = s.characters.find(court.ruler); c != s.characters.end() && c->second.alive()) s.former_rulers[court.ruler] = {junior, "union", s.today};
    }
    court.ruler = top.ruler;
    court.heir = top.heir;
    court.reign_start = s.today;
    s.crown_unions.push_back({junior, senior, kind, s.today});
    s.contests.erase(junior);
    if (kind == "personal") {
        auto& rel = s.campaign.relations;
        if (std::none_of(rel.begin(), rel.end(), [&](const world::Relation& x) { return x.type == "personal_union" && x.a == junior && x.b == senior; }))
            rel.push_back({"personal_union", junior, senior, format_iso(s.date()), "game", "", why});
    }
    s.changes.owners = true;
    mirror(s, junior);
    s.log.push_back({s.today, "crown_union", junior, name_of(s, junior) + " e " + name_of(s, senior) + " hanno ora lo stesso sovrano, " + person(s, top.ruler) + " (" + why + "): restano due Stati"});
    return {true, {}};
}

void dissolve_union(GameState& s, const std::string& junior, const std::string& why, bool leaves_claim) {
    const CrownUnion* u = union_of(s, junior);
    if (!u) return;
    const std::string senior = u->senior;
    auto& rel = s.campaign.relations;
    rel.erase(std::remove_if(rel.begin(), rel.end(), [&](const world::Relation& x) { return x.type == "personal_union" && x.a == junior && x.b == senior; }), rel.end());
    s.crown_unions.erase(std::remove_if(s.crown_unions.begin(), s.crown_unions.end(), [&](const CrownUnion& x) { return x.junior == junior; }), s.crown_unions.end());
    s.changes.owners = true;
    s.log.push_back({s.today, "union_ended", junior, "finisce l'unione tra " + name_of(s, junior) + " e " + name_of(s, senior) + ": " + why});
    if (leaves_claim && s.diplomacy_rules && s.diplomacy_rules->treaties.claim_succession_years > 0)
        if (const world::Nation* n = s.campaign.nation(junior); n && !n->capital.empty())
            (void)add_claim(s, senior, n->capital, "succession", "unione con " + name_of(s, junior) + " finita: " + why,
                            s.today + s.diplomacy_rules->treaties.claim_succession_years * 365);
}

ActionResult can_incorporate(const GameState& s, const MilitaryRules& r, const std::string& senior, const std::string& junior) {
    const CrownUnion* u = union_of(s, junior);
    if (!u || u->senior != senior) return {false, "non c'è un'unione personale con " + name_of(s, junior)};
    if (u->kind != "personal") return {false, "uno Stato sotto sovrano comune conserva la sua politica: non si incorpora"};
    const int years = (s.today - u->since) / 365;
    if (years < r.war.union_incorporate_years) return {false, "unione da " + std::to_string(years) + " anni: ne servono " + std::to_string(r.war.union_incorporate_years)};
    if (at_war(s, junior, senior)) return {false, "i due Stati sono in guerra"};
    if (!enemies_of(s, junior).empty()) return {false, name_of(s, junior) + " è in guerra"};
    if (s.contests.count(junior) || s.contests.count(senior)) return {false, "il trono è conteso"};
    if (legitimacy_of(s, senior) < 500) return {false, "la legittimità non basta a un atto di questo peso"};
    if (junior == s.player) return {false, "lo Stato del giocatore non si incorpora"};
    return {true, {}};
}

ActionResult incorporate(GameState& s, const MilitaryRules& r, const std::string& senior, const std::string& junior, bool record) {
    if (auto check = can_incorporate(s, r, senior, junior); !check.ok) return check;
    dissolve_union(s, junior, "i due regni diventano uno", false);
    {
        // ED-3.5: through the one transfer of sovereignty; the senior's capital stays, the junior ends below.
        TransferRequest q;
        for (const auto& [id, p] : s.campaign.provinces)
            if (p.owner == junior) q.provinces.push_back(id);
        q.to = senior;
        q.kind = "incorporation";
        q.category = "dynastic";
        q.cause = name_of(s, junior) + " è incorporato in " + name_of(s, senior) + " dopo una lunga unione delle corone";
        q.cession = CessionMark::Keep;
        q.move_capitals = false;
        if (!q.provinces.empty()) (void)transfer_provinces(s, q);
    }
    std::vector<std::uint64_t> armies;
    for (const auto& [id, a] : s.armies)
        if (a.owner == junior) armies.push_back(id);
    for (const std::uint64_t id : armies) s.armies.at(id).owner = senior;
    s.changes.owners = true;
    if (record) s.diplomatic_history.push_back({s.today, "incorporation", senior, junior, name_of(s, junior) + " è incorporato in " + name_of(s, senior)});
    s.log.push_back({s.today, "incorporation", senior, name_of(s, junior) + " è incorporato in " + name_of(s, senior) + " dopo una lunga unione"});
    // ED-3.3: the junior realm is not left as a state without land: it ends, absorbed by the senior (a dynastic unification).
    absorb_state(s, junior, senior, "unificazione dinastica: incorporato in " + name_of(s, senior) + " dopo una lunga unione delle corone");
    return {true, {}};
}

std::string crown_tie(const GameState& s, const std::string& a, const std::string& b) {
    for (const CrownUnion& u : s.crown_unions)
        if ((u.junior == a && u.senior == b) || (u.junior == b && u.senior == a)) return u.kind == "personal" ? "unione personale: stesso sovrano, due Stati, politica estera comune" : "sovrano comune: stesso sovrano, due Stati, ciascuno con la sua politica";
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == "personal_union" && ((r.a == a && r.b == b) || (r.a == b && r.b == a))) return "unione personale documentata nello scenario: ciascuno ha ancora il suo capo di Stato";
    return {};
}

// --- the throne under pressure -----------------------------------------------------------------------------

ThronePressure throne_pressure(const GameState& s, const std::string& tag, bool crisis) {
    const SuccessionRules& q = rules_of(s);
    ThronePressure t;
    const auto court = s.courts.find(tag);
    if (court == s.courts.end()) return t;
    if (crisis || court->second.heir == 0) t.no_heir = crisis ? q.pressure_crisis : q.pressure_no_heir;
    if (const auto ruler = s.characters.find(court->second.ruler); ruler != s.characters.end() && age_of(s, ruler->second) < q.adult_age) t.minor = q.pressure_minor;
    const int legit = legitimacy_of(s, tag);
    if (legit < q.pressure_legitimacy_below) t.legitimacy = (q.pressure_legitimacy_below - legit) * q.pressure_legitimacy / 1000;
    if (const auto c = s.countries.find(tag); c != s.countries.end() && c->second.stability < 0) t.stability = q.pressure_unstable;
    bool capital_lost = false;
    const int occupied = occupied_share(s, tag, &capital_lost);
    t.occupation = occupied * q.pressure_occupation / 1000 + (capital_lost ? q.pressure_capital : 0);
    t.war = worst_war(s, tag) * q.pressure_war / 100;
    if (const auto p = s.polities.find(tag); p != s.polities.end()) {
        // A strong faction that does not back the government: someone a claimant can lean on.
        int strongest = 0;
        for (const Faction& f : p->second.factions)
            if (!f.in_government && f.support_government < 400) strongest = std::max(strongest, f.power);
        t.families = strongest * q.pressure_families / 1000;
        if (p->second.army_loyalty < q.pressure_army_below) t.army = (q.pressure_army_below - p->second.army_loyalty) * q.pressure_army / 1000;
    }
    for (const Treaty& m : s.treaties)
        if (m.type == "royal_marriage" && (m.a == tag || m.b == tag)) t.foreign = std::max(t.foreign, (t.no_heir > 0 || t.minor > 0) ? q.pressure_foreign : 0);
    t.total = t.no_heir + t.minor + t.legitimacy + t.stability + t.occupation + t.war + t.families + t.army + t.foreign;
    return t;
}

Claimant find_claimant(const GameState& s, const DynastyRules& rules, const std::string& tag) {
    Claimant out;
    const auto court = s.courts.find(tag);
    if (court == s.courts.end() || court->second.law == "elective") return out;
    // Who wore this crown and lives, unless the enemy holds them.
    for (const auto& [id, f] : s.former_rulers) {
        if (f.nation != tag || s.prisoners.count(id)) continue;
        const auto c = s.characters.find(id);
        if (c == s.characters.end() || !c->second.alive() || id == court->second.ruler) continue;
        return {id, {}, "ha già portato questa corona"};
    }
    // The next in line, of age, when the throne went to someone who cannot hold it.
    const auto ruler = s.characters.find(court->second.ruler);
    const bool weak_ruler = ruler == s.characters.end() || age_of(s, ruler->second) < rules.succession.adult_age;
    if (weak_ruler) {
        for (const std::uint64_t id : succession_line(s, rules, tag)) {
            const auto c = s.characters.find(id);
            if (c == s.characters.end() || !c->second.alive() || age_of(s, c->second) < rules.succession.adult_age) continue;
            return {id, {}, "parente adulto del sovrano bambino"};
        }
    }
    // The leader of a great family that stands against the government.
    if (const auto p = s.polities.find(tag); p != s.polities.end()) {
        std::uint64_t best = 0;
        int power = rules.succession.claimant_family_power - 1;
        for (const Faction& f : p->second.factions) {
            if (f.in_government || f.leader == 0 || f.support_government >= 400 || f.power <= power) continue;
            const auto c = s.characters.find(f.leader);
            if (c == s.characters.end() || !c->second.alive() || f.leader == court->second.ruler) continue;
            best = f.leader;
            power = f.power;
        }
        if (best != 0) return {best, {}, "capo della fazione più forte contro il governo"};
    }
    // A foreign house, by marriage.
    for (const Treaty& m : s.treaties) {
        if (m.type != "royal_marriage" || (m.a != tag && m.b != tag)) continue;
        const std::string& other = m.a == tag ? m.b : m.a;
        const auto oc = s.courts.find(other);
        if (oc == s.courts.end() || oc->second.law == "elective" || union_of(s, other)) continue;
        const std::uint64_t id = oc->second.heir != 0 ? oc->second.heir : oc->second.ruler;
        const auto c = s.characters.find(id);
        if (c != s.characters.end() && c->second.alive()) return {id, other, "legato al trono per matrimonio"};
    }
    return out;
}

bool assess_contest(GameState& s, const DynastyRules& rules, const std::string& tag, bool crisis) {
    const SuccessionRules& q = rules.succession;
    if (!q.enabled || s.contests.count(tag) || union_of(s, tag)) return false;
    const ThronePressure t = throne_pressure(s, tag, crisis);
    if (t.total < q.contest_from) return false;
    const Claimant c = find_claimant(s, rules, tag);
    if (c.character == 0) return false;
    SuccessionContest x;
    x.claimant = c.character;
    x.backer = c.backer;
    x.cause = c.why;
    x.since = s.today;
    x.support = std::min(q.contest_start_support, t.total / 2);
    s.contests[tag] = std::move(x);
    ++s.ai_diagnostics["throne:contests_opened"];
    s.log.push_back({s.today, "throne_contested", tag, name_of(s, tag) + ": " + person(s, c.character) + " rivendica il trono (" + c.why + ")"});
    return true;
}

int abdication_pressure(const GameState& s, const std::string& tag) {
    const SuccessionRules& q = rules_of(s);
    bool capital_lost = false;
    const int occupied = occupied_share(s, tag, &capital_lost);
    int total = occupied * q.abdication_occupation / 1000 + (capital_lost ? q.abdication_capital : 0);
    total += worst_war(s, tag) * q.abdication_war / 100;
    const int legit = legitimacy_of(s, tag);
    if (legit < q.pressure_legitimacy_below) total += (q.pressure_legitimacy_below - legit) * q.abdication_legitimacy / 1000;
    if (const auto c = s.countries.find(tag); c != s.countries.end() && c->second.stability < 0) total += q.abdication_unstable;
    if (const auto p = s.polities.find(tag); p != s.polities.end() && p->second.army_loyalty < q.pressure_army_below) total += (q.pressure_army_below - p->second.army_loyalty) * q.abdication_army / 1000;
    return total;
}

ActionResult can_force_abdication(const GameState& s, const std::string& tag) {
    if (!s.dynasty_rules) return {false, "nessuna regola dinastica caricata"};
    if (!individual_ruler(s, tag)) return {false, name_of(s, tag) + " non ha un sovrano individuale"};
    if (union_of(s, tag)) return {false, "il sovrano di " + name_of(s, tag) + " regna altrove: non abdica per questo trono"};
    if (s.courts.at(tag).law == "elective") return {false, "un capo elettivo si sostituisce, non abdica"};
    const std::vector<std::uint64_t> line = succession_line(s, *s.dynasty_rules, tag);
    for (const std::uint64_t id : line) {
        const auto c = s.characters.find(id);
        if (c != s.characters.end() && c->second.alive() && age_of(s, c->second) >= s.dynasty_rules->succession.adult_age) return {true, {}};
    }
    return {false, "nessun erede adulto a cui passare il trono"};
}

ActionResult force_abdication(GameState& s, const std::string& tag, const std::string& why, const std::string& how) {
    if (auto check = can_force_abdication(s, tag); !check.ok) return check;
    const SuccessionRules& q = s.dynasty_rules->succession;
    const std::uint64_t old = s.courts.at(tag).ruler;
    const std::string name = person(s, old);
    s.former_rulers[old] = {tag, how, s.today};
    s.log.push_back({s.today, "abdication", tag, name + " è costretto ad abdicare: " + why});
    (void)succeed(s, *s.dynasty_rules, tag, name + " abdica, " + why, true);
    change_legitimacy(s, tag, -q.abdication_legitimacy_cost);
    if (const auto c = s.countries.find(tag); c != s.countries.end()) c->second.stability -= q.abdication_stability_cost;
    ++s.ai_diagnostics["throne:abdications"];
    return {true, {}};
}

void after_succession(GameState& s, const DynastyRules& rules, const std::string& tag, std::uint64_t ruler, bool crisis) {
    const SuccessionRules& q = rules.succession;
    if (!q.enabled) return;
    const Court& court = s.courts.at(tag);
    // The crowns tied to this one: the same heir takes them, unless the house has failed or their law refuses this person.
    std::vector<std::string> juniors;
    for (const CrownUnion& u : s.crown_unions)
        if (u.senior == tag) juniors.push_back(u.junior);
    const Character& c = s.characters.at(ruler);
    for (const std::string& junior : juniors) {
        Court& jc = s.courts.at(junior);
        if (crisis) {
            dissolve_union(s, junior, "la casa regnante si è estinta");
            jc.ruler = 0;  // the person who sat there is not this throne's to bury: it may be alive, on the other
            jc.heir = 0;
            (void)succeed(s, rules, junior, "il trono torna libero alla fine dell'unione");
            continue;
        }
        if (jc.law == "agnatic" && c.sex == 'f') {
            dissolve_union(s, junior, "la legge di " + name_of(s, junior) + " non ammette una regina");
            jc.ruler = 0;
            jc.heir = 0;
            (void)succeed(s, rules, junior, "il trono torna libero alla fine dell'unione");
            continue;
        }
        jc.ruler = ruler;
        jc.heir = court.heir;
        jc.reign_start = s.today;
        mirror(s, junior);
        s.log.push_back({s.today, "union_follows", junior, name_of(s, junior) + " riconosce " + c.name + ", nuovo sovrano di " + name_of(s, tag)});
    }
    // A minor reigns under a regency: an adult of the family or a council.
    if (age_of(s, c) < q.adult_age && court.law != "elective") {
        CrownState& crown = s.crowns[tag];
        crown.regency = true;
        crown.regent = 0;
        for (const std::uint64_t id : succession_line(s, rules, tag)) {
            const auto h = s.characters.find(id);
            if (h != s.characters.end() && h->second.alive() && age_of(s, h->second) >= q.adult_age) {
                crown.regent = id;
                break;
            }
        }
        change_legitimacy(s, tag, -q.minor_legitimacy_cost);
        ++s.ai_diagnostics["throne:minor_reigns"];
        s.log.push_back({s.today, "regency", tag, name_of(s, tag) + ": " + c.name + " ha " + std::to_string(age_of(s, c)) + " anni, " + (crown.regent != 0 ? "reggenza di " + person(s, crown.regent) : std::string("governa un consiglio di reggenza"))});
    }
    if (crisis) change_legitimacy(s, tag, -q.crisis_legitimacy_cost);
    s.contests.erase(tag);
    (void)assess_contest(s, rules, tag, crisis);
}

namespace {

void end_contest(GameState& s, const std::string& tag, const std::string& words) {
    s.log.push_back({s.today, "contest_ended", tag, name_of(s, tag) + ": " + words});
    if (const auto p = s.contests.find(tag); p != s.contests.end()) s.former_rulers.erase(p->second.claimant);
    s.contests.erase(tag);
}

// The claimant takes the throne.
void claimant_wins(GameState& s, const DynastyRules& rules, const std::string& tag, const SuccessionContest& contest) {
    const std::uint64_t old = s.courts.at(tag).ruler;
    const std::string claimant = person(s, contest.claimant);
    if (!contest.backer.empty() && can_unite_crowns(s, tag, contest.backer).ok) {
        const std::uint64_t backer_ruler = s.courts.at(contest.backer).ruler;
        (void)unite_crowns(s, tag, contest.backer, "personal", "il pretendente sostenuto da fuori ha vinto");
        s.contests.erase(tag);
        (void)backer_ruler;
    } else {
        if (const auto c = s.characters.find(old); c != s.characters.end() && c->second.alive()) s.former_rulers[old] = {tag, "deposed", s.today};
        Court& court = s.courts.at(tag);
        court.ruler = contest.claimant;
        s.characters.at(contest.claimant).nation = tag;
        s.former_rulers.erase(contest.claimant);
        court.reign_start = s.today;
        court.heir = 0;
        for (const std::uint64_t id : succession_line(s, rules, tag))
            if (id != contest.claimant) {
                court.heir = id;
                break;
            }
        mirror(s, tag);
        s.contests.erase(tag);
    }
    ++s.ai_diagnostics["throne:claimants_won"];
    s.log.push_back({s.today, "contest_won", tag, name_of(s, tag) + ": " + claimant + " vince la contesa e prende il trono"});
}

void contest_month(GameState& s, const DynastyRules& rules, const std::string& tag) {
    const SuccessionRules& q = rules.succession;
    SuccessionContest& c = s.contests.at(tag);
    const auto person_it = s.characters.find(c.claimant);
    const bool in_enemy_hands = s.prisoners.count(c.claimant) > 0;
    if (provinces_held(s, tag) == 0) {
        s.contests.erase(tag);  // no realm left to fight over
        return;
    }
    if (person_it == s.characters.end() || !person_it->second.alive() || in_enemy_hands) {
        end_contest(s, tag, in_enemy_hands ? "il pretendente è prigioniero: la contesa si spegne" : "il pretendente è morto: la contesa finisce");
        return;
    }
    // The crown's strength against the conditions that feed the claim, today. Nothing here is drawn.
    const ThronePressure t = throne_pressure(s, tag);
    int crown = legitimacy_of(s, tag) * q.crown_legitimacy / 1000;
    if (const auto p = s.polities.find(tag); p != s.polities.end()) crown += p->second.army_loyalty * q.crown_army / 1000;
    if (const auto ce = s.countries.find(tag); ce != s.countries.end() && ce->second.stability >= 0) crown += q.crown_stable;
    int backing = 0;
    if (!c.backer.empty() && provinces_held(s, c.backer) > 0) backing = q.backer_support;
    c.support = std::clamp(c.support + (t.total + backing - crown) / q.support_divisor, 0, 1000);
    change_legitimacy(s, tag, -q.contest_legitimacy_monthly);
    if (!c.civil_war && c.support >= q.civil_war_from) {
        c.civil_war = true;
        c.war_since = s.today;
        ++s.ai_diagnostics["throne:civil_wars"];
        if (const auto ce = s.countries.find(tag); ce != s.countries.end()) ce->second.stability -= q.civil_war_stability;
        s.log.push_back({s.today, "contest_civil_war", tag, name_of(s, tag) + ": la contesa per il trono diventa guerra civile, " + person(s, c.claimant) + " contro " + person(s, s.courts.at(tag).ruler)});
    }
    if (c.civil_war) {
        if (const auto ce = s.countries.find(tag); ce != s.countries.end() && ce->second.treasury > 0) {
            const Money lost = ce->second.treasury * q.civil_war_treasury / 1000;
            ce->second.treasury -= lost;
            trace_treasury(s, ce->second, "civil_war", -lost);
        }
        const int months = (s.today - c.war_since) / 30;
        if (c.support >= q.claimant_wins_at || (months >= q.civil_war_max_months && c.support >= 500)) {
            const SuccessionContest done = c;
            claimant_wins(s, rules, tag, done);
            return;
        }
        if (c.support <= q.claimant_loses_at || months >= q.civil_war_max_months) {
            end_contest(s, tag, person(s, c.claimant) + " perde la guerra civile");
            ++s.ai_diagnostics["throne:claimants_lost"];
            return;
        }
        return;
    }
    if (c.support <= q.claimant_loses_at) {
        end_contest(s, tag, "la pretesa di " + person(s, c.claimant) + " non trova seguito");
        ++s.ai_diagnostics["throne:claims_faded"];
    }
}

void months_of_thrones(GameState& s, const DynastyRules& rules) {
    const SuccessionRules& q = rules.succession;
    // Regencies for a minor end at its majority (those for a captive, at its release).
    for (auto& [tag, crown] : s.crowns) {
        if (!crown.regency) continue;
        const auto court = s.courts.find(tag);
        if (court == s.courts.end() || s.prisoners.count(court->second.ruler)) continue;
        const auto ruler = s.characters.find(court->second.ruler);
        if (ruler == s.characters.end() || age_of(s, ruler->second) < q.adult_age) continue;
        crown.regency = false;
        crown.regent = 0;
        s.log.push_back({s.today, "regency_over", tag, ruler->second.name + " è maggiorenne: finisce la reggenza"});
    }
    std::vector<std::string> open;
    for (const auto& [tag, c] : s.contests) open.push_back(tag);
    for (const std::string& tag : open)
        if (s.contests.count(tag)) contest_month(s, rules, tag);
    // The month's look at each throne: a contest that the conditions now call for, an abdication.
    for (const auto& [tag, court] : s.courts) {
        if (court.law == "elective" || !individual_ruler(s, tag) || provinces_held(s, tag) == 0) continue;
        if (!s.contests.count(tag) && !enemies_of(s, tag).empty()) (void)assess_contest(s, rules, tag, false);
    }
    std::vector<std::string> pressed;
    for (const auto& [tag, country] : s.countries) {
        if (!individual_ruler(s, tag) || (enemies_of(s, tag).empty() && legitimacy_of(s, tag) >= q.pressure_legitimacy_below)) continue;
        if (provinces_held(s, tag) == 0) continue;
        if (s.prisoners.count(s.courts.at(tag).ruler)) continue;  // it cannot be made to sign anything: the court waits, or proclaims the heir
        if (abdication_pressure(s, tag) >= q.abdication_from && can_force_abdication(s, tag).ok) pressed.push_back(tag);
    }
    for (const std::string& tag : pressed) (void)force_abdication(s, tag, "la guerra perduta e il regno in rovina gli tolgono il trono");
    // The former rulers are mortal like everyone, documented or not.
    if (s.date().month == 1) {
        std::vector<std::uint64_t> dead;
        for (const auto& [id, f] : s.former_rulers) {
            const auto c = s.characters.find(id);
            if (c == s.characters.end() || !c->second.alive()) {
                dead.push_back(id);
                continue;
            }
            const int age = age_of(s, c->second);
            int chance = 0;
            for (const auto& [upto, permille] : rules.mortality)
                if (age <= upto) {
                    chance = permille;
                    break;
                }
            Rng rng = Rng::stream(s.seed, "former_ruler:" + std::to_string(id), s.date().year);
            if (rng.range(0, 999) < chance) {
                c->second.death = s.today;
                dead.push_back(id);
            }
        }
        for (const std::uint64_t id : dead) s.former_rulers.erase(id);
    }
}

}  // namespace

void install_succession(Simulation& simulation, std::shared_ptr<const DynastyRules> rules) {
    if (!rules || !rules->succession.enabled) return;
    simulation.add_system("succession", Phase::Monthly, [rules](GameState& s, Rng&) { months_of_thrones(s, *rules); });
}

}  // namespace aeternum::sim

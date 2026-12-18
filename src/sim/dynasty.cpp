#include "sim/dynasty.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <optional>

#include <nlohmann/json.hpp>

#include "sim/political_events.hpp"
#include "sim/random.hpp"
#include "sim/succession.hpp"

namespace aeternum::sim {

using json = nlohmann::json;

namespace {

constexpr double kYear = 365.2425;

int year_of(const std::string& partial) {
    if (partial.size() >= 4 && std::all_of(partial.begin(), partial.begin() + 4, [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }))
        return std::stoi(partial.substr(0, 4));
    return 0;
}

int day_of_year(int year, Rng& rng) { return to_serial(Date{year, 1, 1}) + rng.range(0, 364); }

std::string nation_name(const GameState& s, const std::string& tag) {
    const world::Nation* n = s.campaign.nation(tag);
    return n ? n->name : tag;
}

// Title of a ruler from the kind of polity, when the dataset has none.
std::string title_for(const world::Nation& n) {
    static const std::map<std::string, std::string> titles = {
        {"kingdom", "re"},          {"empire", "imperatore"},  {"duchy", "duca"},        {"grand_duchy", "granduca"},  {"marquisate", "marchese"},
        {"march", "marchese"},      {"county", "conte"},       {"principality", "principe"}, {"grand_principality", "gran principe"},
        {"lordship", "signore"},    {"sultanate", "sultano"},  {"emirate", "emiro"},     {"khanate", "khan"},          {"beylik", "bey"},
        {"despotate", "despota"},   {"electorate", "principe elettore"}, {"landgraviate", "langravio"}, {"shogunate", "shōgun"},
        {"chiefdom", "capo"},       {"republic", "capo della repubblica"}, {"city_state", "capo della città"}, {"theocracy", "capo religioso"},
        {"prince_bishopric", "principe vescovo"}, {"military_order", "gran maestro"}, {"merchant_company", "governatore"},
        {"league", "capo della lega"}, {"confederation", "capo della confederazione"}, {"tribal_confederation", "capo della confederazione"},
        {"personal_union", "sovrano"}, {"military_lordship", "signore della guerra"}, {"colony", "governatore"}, {"co_principality", "co-principe"},
        {"alliance_empire", "capo dell'alleanza"}};
    if (!n.head.title.empty()) return n.head.title;
    const auto it = titles.find(n.entity_type);
    return it == titles.end() ? "sovrano" : it->second;
}

const std::string& pick(const std::vector<std::string>& list, Rng& rng) {
    static const std::string none = "?";
    if (list.empty()) return none;
    return list[static_cast<std::size_t>(rng.range(0, static_cast<int>(list.size()) - 1))];
}

std::string full_name(const NameTradition& t, const std::string& given, const std::string& house) {
    std::string out = t.pattern.empty() ? "{given} {house}" : t.pattern;
    auto put = [&](const std::string& key, const std::string& value) {
        if (const auto at = out.find(key); at != std::string::npos) out.replace(at, key.size(), value);
    };
    put("{given}", given);
    put("{house}", house);
    return out;
}

std::vector<std::string> pick_traits(const DynastyRules& r, Rng& rng) {
    std::vector<std::string> out;
    for (int guard = 0; static_cast<int>(out.size()) < r.traits_per_ruler && guard < 40 && !r.traits.empty(); ++guard) {
        const Trait& t = r.traits[static_cast<std::size_t>(rng.range(0, static_cast<int>(r.traits.size()) - 1))];
        const bool clash = std::any_of(out.begin(), out.end(), [&](const std::string& o) { return o == t.id || o == t.opposite || r.trait(o)->opposite == t.id; });
        if (!clash) out.push_back(t.id);
    }
    return out;
}

Character& add_character(GameState& s, Character c) {
    c.id = s.next_character_id++;
    return s.characters[c.id] = std::move(c);
}

// Serial day of a documented partial date, and whether it names the day.
std::optional<int> documented_day(const std::string& iso, Rng& rng, bool& exact) {
    if (iso.size() < 4) return std::nullopt;
    const int y = year_of(iso);
    if (y == 0) return std::nullopt;
    const int m = iso.size() >= 7 ? std::stoi(iso.substr(5, 2)) : 0;
    const int d = iso.size() >= 10 ? std::stoi(iso.substr(8, 2)) : 0;
    exact = d != 0;
    if (d != 0) return to_serial(Date{y, m, d});
    if (m != 0) return to_serial(Date{y, m, 1}) + rng.range(0, 27);
    return to_serial(Date{y, 1, 1}) + rng.range(0, 364);
}

// The full name of a generated member of a house: with the house's name when the
// house is known, otherwise by the relation to a documented ruler.
std::string member_name(const GameState& s, const DynastyRules& r, const world::Nation& n, const std::string& given, const std::string& dynasty,
                        const Character* parent, char sex, bool child) {
    const auto d = s.dynasties.find(dynasty);
    if (d != s.dynasties.end() && !d->second.name.empty()) return full_name(r.tradition_of(n), given, d->second.name);
    if (parent) return given + ", " + (child ? (sex == 'f' ? "figlia di " : "figlio di ") : (sex == 'f' ? "sorella di " : "fratello di ")) + parent->name;
    return given;
}

// A child (or, for a young ruler, a sibling) as heir of the court's ruler.
std::uint64_t generate_heir(GameState& s, const DynastyRules& r, const world::Nation& n, Rng& rng, bool newborn) {
    Court& court = s.courts[n.tag];
    const auto rit = s.characters.find(court.ruler);
    if (court.law == "elective" || rit == s.characters.end()) return 0;
    const Character ruler = rit->second;
    const NameTradition& t = r.tradition_of(n);
    const int ruler_age = age_of(s, ruler);
    const bool child = newborn || ruler_age >= r.child_min_parent_age;
    char sex = 'm';
    if (court.law == "male_preference" && rng.range(0, 999) < (newborn ? r.daughter_share : 180)) sex = 'f';
    Character h;
    h.nation = n.tag;
    h.sex = sex;
    h.given = pick(sex == 'f' ? t.female : t.male, rng);
    h.dynasty = ruler.dynasty;
    if (child) {
        h.father = ruler.id;
        h.birth = newborn ? s.today : ruler.birth + static_cast<int>(kYear * rng.range(r.parent_gap_min, std::max(r.parent_gap_min, std::min(r.parent_gap_max, ruler_age - 1))));
        h.birth = std::min(h.birth, s.today);
    } else {
        h.father = ruler.father;  // a brother: same father, when known
        h.birth = std::min(s.today - static_cast<int>(kYear * 14), ruler.birth + static_cast<int>(kYear * rng.range(1, 8)));
    }
    h.name = member_name(s, r, n, h.given, h.dynasty, &ruler, sex, child);
    h.traits = pick_traits(r, rng);
    h.note = newborn ? "nato durante la partita" : "personaggio generato: l'erede del " + s.campaign.start_date.substr(0, 4) + " non è nei dati";
    if (!child) h.note += " (fratello del sovrano)";
    const Character& added = add_character(s, h);
    court.heir = added.id;
    return added.id;
}

void log_court(GameState& s, const std::string& tag, const std::string& kind, const std::string& text) { s.log.push_back({s.today, kind, tag, text}); }

// Keeps the dataset's head of state, shown by the card and saved, in step with the court.
void mirror_head(GameState& s, const std::string& tag) {
    const Character* ruler = ruler_of(s, tag);
    for (world::Nation& n : s.campaign.nations) {
        if (n.tag != tag || !ruler) continue;
        if (ruler->historical) continue;  // the documented ruler stays as the dataset says
        // A generated successor: nothing of the documented person stays on the record.
        world::RulerInfo h;
        h.name = ruler->name;
        h.sex = ruler->sex;
        h.title = s.courts.at(tag).title;
        h.reign_start = format_iso(s.date()).substr(0, 4);
        h.status = "generated";
        h.notes = "personaggio generato dal gioco, non storico";
        n.head = std::move(h);
        n.ruler = ruler->name;
        s.changes.heads = true;
    }
}

std::uint64_t first_valid(const GameState& s, const std::vector<std::uint64_t>& line) {
    for (const std::uint64_t id : line)
        if (const auto it = s.characters.find(id); it != s.characters.end() && it->second.alive()) return id;
    return 0;
}

void build_courts(GameState& s, const DynastyRules& r) {
    for (const world::Nation& n : s.campaign.nations) {
        Rng rng = Rng::stream(s.seed, "dynasty:" + n.tag, s.start_day);
        const NameTradition& t = r.tradition_of(n);
        Court& court = s.courts[n.tag];
        court.law = r.elective(n) ? "elective" : (t.law.empty() ? "male_preference" : t.law);
        court.title = title_for(n);
        Character ruler;
        ruler.nation = n.tag;
        ruler.traits = pick_traits(r, rng);
        if (n.head.empty() && !n.government_kind.empty()) {
            // The data say who governs and it is not one identified person (a council, a
            // vacancy, a contest, no one documented): no ruler is invented (docs/rulers.md).
            court.title = n.government_office;
            continue;
        }
        if (!n.head.empty()) {
            // The documented ruler: name, reign and identity from the dataset. The game
            // needs a birth day for its own rules (the ages of generated heirs); when the
            // documented date does not name the day it estimates one inside it, and with
            // no date at all it estimates the year, as before. The estimate is never shown.
            ruler.name = n.head.name;
            ruler.given = n.head.name.substr(0, n.head.name.find(' '));
            ruler.sex = n.head.sex;
            ruler.historical = true;
            ruler.birth_estimated = true;
            const int start = year_of(n.head.reign_start);
            const int born = start > 0 ? start - rng.range(r.reign_start_min, r.reign_start_max)
                                       : s.date().year - rng.range(court.law == "elective" ? r.elective_head_min : r.generated_ruler_min,
                                                                    court.law == "elective" ? r.elective_head_max : r.generated_ruler_max);
            ruler.birth = day_of_year(std::min(born, s.date().year - 16), rng);
            bool exact = false;
            if (const auto day = documented_day(n.head.birth, rng, exact); day && *day <= s.today) {
                ruler.birth = *day;
                ruler.birth_estimated = !exact;
            }
            ruler.person = n.head.wikidata;
            ruler.short_name = n.head.short_name;
            ruler.full_name = n.head.full_name;
            ruler.birth_date = n.head.birth;
            ruler.birth_calendar = n.head.birth_calendar;
            ruler.religion = n.head.religion.empty() || n.head.religion_source != "office" ? n.head.religion : n.head.religion + " (dalla carica ricoperta)";
            ruler.culture = n.head.culture;
            ruler.note = "sovrano documentato nello scenario del " + s.campaign.start_date.substr(0, 4);
            Dynasty d{"dyn_" + n.tag, "", n.tag, false};
            s.dynasties[d.id] = d;
            ruler.dynasty = d.id;
        } else {
            // Not documented: a ruler of the state's tradition, from a generated house.
            const bool elective = court.law == "elective";
            ruler.sex = 'm';
            ruler.given = pick(t.male, rng);
            Dynasty d{"dyn_" + n.tag, pick(t.houses, rng), n.tag, true};
            s.dynasties[d.id] = d;
            ruler.dynasty = d.id;
            ruler.name = full_name(t, ruler.given, d.name);
            ruler.birth = day_of_year(s.date().year - rng.range(elective ? r.elective_head_min : r.generated_ruler_min, elective ? r.elective_head_max : r.generated_ruler_max), rng);
            ruler.note = "personaggio generato: il capo di Stato del " + s.campaign.start_date.substr(0, 4) + " non è nei dati";
        }
        court.ruler = add_character(s, ruler).id;
        court.reign_start = 0;
        if (court.law != "elective") generate_heir(s, r, n, rng, false);
    }
}

void yearly(GameState& s, const DynastyRules& r, Rng& rng) {
    for (const world::Nation& n : s.campaign.nations) {
        const auto cit = s.courts.find(n.tag);
        if (cit == s.courts.end() || is_dissolved(s, n.tag)) continue;  // ED-3.3: a dissolved state's court is history
        if (union_of(s, n.tag)) continue;  // E4.5.1: one person on two thrones lives and dies once, on the senior's
        // Deaths: only generated characters roll; documented reigns end on the dataset's date.
        for (const std::uint64_t id : {cit->second.heir, cit->second.ruler}) {
            auto it = s.characters.find(id);
            if (it == s.characters.end() || !it->second.alive() || it->second.historical) continue;
            const int age = age_of(s, it->second);
            int chance = 0;
            for (const auto& [upto, permille] : r.mortality)
                if (age <= upto) {
                    chance = permille;
                    break;
                }
            if (rng.range(0, 999) >= chance) continue;
            it->second.death = s.today;
            if (id == s.courts[n.tag].ruler) {
                succeed(s, r, n.tag, "morte di " + it->second.name + " a " + std::to_string(age) + " anni");
            } else {
                Court& court = s.courts[n.tag];
                log_court(s, n.tag, "heir_died", nation_name(s, n.tag) + ": muore l'erede " + it->second.name);
                court.heir = 0;
                const auto line = succession_line(s, r, n.tag);
                court.heir = first_valid(s, line);
            }
        }
        // Births: a ruler of age with no heir has a child, the new heir.
        Court& court = s.courts[n.tag];
        const auto ruler = s.characters.find(court.ruler);
        if (court.law == "elective" || court.heir != 0 || ruler == s.characters.end() || !ruler->second.alive()) continue;
        const int age = age_of(s, ruler->second);
        if (age < r.birth_min_age || age > r.birth_max_age || rng.range(0, 999) >= r.birth_chance) continue;
        if (const std::uint64_t h = generate_heir(s, r, n, rng, true)) {
            const Character& c = s.characters.at(h);
            log_court(s, n.tag, "heir_born", nation_name(s, n.tag) + ": nasce " + c.name + ", erede di " + ruler->second.name);
        }
    }
}

}  // namespace

TraitEffects& TraitEffects::operator+=(const TraitEffects& o) {
    war_chance += o.war_chance;
    alliance_chance += o.alliance_chance;
    war_strength += o.war_strength;
    alliance_opinion += o.alliance_opinion;
    pact_opinion += o.pact_opinion;
    peace_score += o.peace_score;
    betrayal += o.betrayal;
    return *this;
}

const Trait* DynastyRules::trait(const std::string& id) const {
    for (const Trait& t : traits)
        if (t.id == id) return &t;
    return nullptr;
}

const NameTradition& DynastyRules::tradition_of(const world::Nation& n) const {
    for (const std::string& c : n.cultures)
        if (const auto it = cultures.find(c); it != cultures.end())
            if (const auto t = traditions.find(it->second); t != traditions.end()) return t->second;
    return traditions.at(fallback);
}

bool DynastyRules::elective(const world::Nation& n) const {
    return std::find(elective_kinds.begin(), elective_kinds.end(), n.entity_type) != elective_kinds.end();
}

std::optional<DynastyRules> load_dynasty_rules(const std::filesystem::path& dynasty, const std::filesystem::path& names, geo::IssueLog& log) {
    auto read = [&](const std::filesystem::path& p) -> std::optional<json> {
        std::ifstream in(p, std::ios::binary);
        if (!in) {
            log.error("dynasty.missing", p.generic_string() + ": not found");
            return std::nullopt;
        }
        json j = json::parse(in, nullptr, false);
        if (j.is_discarded() || !j.is_object()) {
            log.error("dynasty.json", p.generic_string() + ": not a JSON object");
            return std::nullopt;
        }
        return j;
    };
    const auto d = read(dynasty), n = read(names);
    if (!d || !n) return std::nullopt;
    DynastyRules r;
    try {
        r.elective_kinds = d->at("elective_kinds").get<std::vector<std::string>>();
        const json& a = d->at("age");
        r.reign_start_min = a.at("reign_start_min").get<int>();
        r.reign_start_max = a.at("reign_start_max").get<int>();
        r.generated_ruler_min = a.at("generated_ruler_min").get<int>();
        r.generated_ruler_max = a.at("generated_ruler_max").get<int>();
        r.parent_gap_min = a.at("parent_gap_min").get<int>();
        r.parent_gap_max = a.at("parent_gap_max").get<int>();
        r.child_min_parent_age = a.at("child_min_parent_age").get<int>();
        r.elective_head_min = a.at("elective_head_min").get<int>();
        r.elective_head_max = a.at("elective_head_max").get<int>();
        for (const json& b : d->at("mortality").at("bands")) r.mortality.emplace_back(b.at(0).get<int>(), b.at(1).get<int>());
        const json& bi = d->at("births");
        r.birth_min_age = bi.at("min_age").get<int>();
        r.birth_max_age = bi.at("max_age").get<int>();
        r.birth_chance = bi.at("chance").get<int>();
        r.daughter_share = bi.at("daughter_share").get<int>();
        r.traits_per_ruler = d->at("traits_per_ruler").get<int>();
        if (d->contains("succession")) {
            const json& x = d->at("succession");
            SuccessionRules& q = r.succession;
            q.enabled = x.at("enabled").get<bool>();
            const auto share = [&](const char* name) { return static_cast<int>(std::lround(x.at(name).get<double>() * 1000)); };
            q.adult_age = x.at("adult_age").get<int>();
            q.contest_from = share("contest_from");
            q.contest_start_support = share("contest_start_support");
            q.pressure_crisis = share("pressure_crisis");
            q.pressure_no_heir = share("pressure_no_heir");
            q.pressure_minor = share("pressure_minor");
            q.pressure_legitimacy_below = share("pressure_legitimacy_below");
            q.pressure_legitimacy = share("pressure_legitimacy");
            q.pressure_unstable = share("pressure_unstable");
            q.pressure_occupation = share("pressure_occupation");
            q.pressure_capital = share("pressure_capital");
            q.pressure_war = share("pressure_war");
            q.pressure_families = share("pressure_families");
            q.pressure_army_below = share("pressure_army_below");
            q.pressure_army = share("pressure_army");
            q.pressure_foreign = share("pressure_foreign");
            q.claimant_family_power = share("claimant_family_power");
            q.crown_legitimacy = share("crown_legitimacy");
            q.crown_army = share("crown_army");
            q.crown_stable = share("crown_stable");
            q.backer_support = share("backer_support");
            q.support_divisor = x.at("support_divisor").get<int>();
            q.contest_legitimacy_monthly = share("contest_legitimacy_monthly");
            q.civil_war_from = share("civil_war_from");
            q.civil_war_stability = share("civil_war_stability");
            q.civil_war_treasury = share("civil_war_treasury");
            q.civil_war_max_months = x.at("civil_war_max_months").get<int>();
            q.claimant_wins_at = share("claimant_wins_at");
            q.claimant_loses_at = share("claimant_loses_at");
            q.abdication_from = share("abdication_from");
            q.abdication_occupation = share("abdication_occupation");
            q.abdication_capital = share("abdication_capital");
            q.abdication_war = share("abdication_war");
            q.abdication_legitimacy = share("abdication_legitimacy");
            q.abdication_unstable = share("abdication_unstable");
            q.abdication_army = share("abdication_army");
            q.abdication_legitimacy_cost = share("abdication_legitimacy_cost");
            q.abdication_stability_cost = share("abdication_stability_cost");
            q.minor_legitimacy_cost = share("minor_legitimacy_cost");
            q.crisis_legitimacy_cost = share("crisis_legitimacy_cost");
            if (q.support_divisor <= 0) throw std::runtime_error("succession.support_divisor deve essere positivo");
        }
        for (const auto& [id, t] : d->at("traits").items()) {
            if (id.rfind('$', 0) == 0) continue;
            Trait x;
            x.id = id;
            x.name = t.at("name").get<std::string>();
            x.opposite = t.value("opposite", "");
            x.summary = t.value("summary", "");
            x.effects = {t.at("war_chance").get<int>(),     t.at("alliance_chance").get<int>(), t.at("war_strength").get<int>(), t.at("alliance_opinion").get<int>(),
                         t.at("pact_opinion").get<int>(),   t.at("peace_score").get<int>(),     t.at("betrayal").get<int>()};
            r.traits.push_back(std::move(x));
        }
        std::sort(r.traits.begin(), r.traits.end(), [](const Trait& x, const Trait& y) { return x.id < y.id; });  // a fixed order for the draws
        r.fallback = n->at("fallback").get<std::string>();
        for (const auto& [id, t] : n->at("traditions").items()) {
            NameTradition x;
            x.id = id;
            x.pattern = t.at("pattern").get<std::string>();
            x.law = t.at("law").get<std::string>();
            x.male = t.at("male").get<std::vector<std::string>>();
            x.female = t.at("female").get<std::vector<std::string>>();
            x.houses = t.at("houses").get<std::vector<std::string>>();
            if (x.male.empty() || x.female.empty() || x.houses.empty()) throw std::runtime_error("tradizione " + id + " senza nomi o casate");
            if (x.law != "male_preference" && x.law != "agnatic") throw std::runtime_error("tradizione " + id + ": legge " + x.law + " sconosciuta");
            r.traditions[id] = std::move(x);
        }
        for (const auto& [culture, tradition] : n->at("cultures").items()) {
            const std::string t = tradition.get<std::string>();
            if (!r.traditions.count(t)) throw std::runtime_error("cultura " + culture + ": tradizione " + t + " inesistente");
            r.cultures[culture] = t;
        }
        if (!r.traditions.count(r.fallback)) throw std::runtime_error("tradizione di ripiego " + r.fallback + " inesistente");
    } catch (const std::exception& ex) {
        log.error("dynasty.field", std::string(ex.what()));
        return std::nullopt;
    }
    if (r.traits.size() < static_cast<std::size_t>(r.traits_per_ruler) || r.mortality.empty()) {
        log.error("dynasty.values", "too few traits or no mortality bands");
        return std::nullopt;
    }
    return r;
}

const Character* ruler_of(const GameState& s, const std::string& tag) {
    const auto c = s.courts.find(tag);
    if (c == s.courts.end()) return nullptr;
    const auto it = s.characters.find(c->second.ruler);
    return it == s.characters.end() ? nullptr : &it->second;
}

const Character* heir_of(const GameState& s, const std::string& tag) {
    const auto c = s.courts.find(tag);
    if (c == s.courts.end() || c->second.heir == 0) return nullptr;
    const auto it = s.characters.find(c->second.heir);
    return it == s.characters.end() || !it->second.alive() ? nullptr : &it->second;
}

int age_of(const GameState& s, const Character& c) {
    const int until = c.alive() ? s.today : c.death;
    return std::max(0, static_cast<int>((until - c.birth) / kYear));
}

std::string relation_to_ruler(const GameState& s, const Character& c) {
    const Character* ruler = ruler_of(s, c.nation);
    if (!ruler) return "";
    if (ruler->id == c.id) return "sovrano";
    if (c.father != 0 && c.father == ruler->id) return c.sex == 'f' ? "figlia" : "figlio";
    if (c.father != 0 && c.father == ruler->father) return c.sex == 'f' ? "sorella" : "fratello";
    return c.sex == 'f' ? "parente" : "parente";
}

std::vector<std::uint64_t> succession_line(const GameState& s, const DynastyRules&, const std::string& tag) {
    std::vector<std::uint64_t> line;
    const auto cit = s.courts.find(tag);
    if (cit == s.courts.end() || cit->second.law == "elective") return line;
    const Court& court = cit->second;
    const auto rit = s.characters.find(court.ruler);
    if (court.heir != 0) line.push_back(court.heir);
    if (court.law == "designated") return line;  // phase 3.1: only the heir the ruler designated; without one, a crisis
    if (rit == s.characters.end()) return line;
    // Children of the ruler, then siblings: men first (both laws), eldest first; women only if the law allows.
    auto add_family = [&](std::uint64_t father) {
        if (father == 0) return;
        std::vector<const Character*> kin;
        for (const auto& [id, c] : s.characters)
            if (c.father == father && c.id != court.ruler && c.alive() && std::find(line.begin(), line.end(), c.id) == line.end()) kin.push_back(&c);
        std::stable_sort(kin.begin(), kin.end(), [](const Character* a, const Character* b) {
            if (a->sex != b->sex) return a->sex == 'm';
            return a->birth < b->birth;
        });
        for (const Character* c : kin)
            if (c->sex == 'm' || court.law == "male_preference") line.push_back(c->id);
    };
    add_family(rit->second.id);
    add_family(rit->second.father);
    return line;
}

TraitEffects ruler_effects(const GameState& s, const DynastyRules& r, const std::string& tag) {
    TraitEffects out;
    if (const Character* c = ruler_of(s, tag))
        for (const std::string& id : c->traits)
            if (const Trait* t = r.trait(id)) out += t->effects;
    return out;
}

std::uint64_t succeed(GameState& s, const DynastyRules& r, const std::string& tag_asked, const std::string& reason, bool keep_alive) {
    // E4.5.1: in a union there is one throne to fill, the senior's; the junior follows. A documented union of the
    // scenario takes the same form at the first change of reign of its junior, if the senior has a person to give it.
    std::string tag = tag_asked;
    if (r.succession.enabled) {
        if (const CrownUnion* u = union_of(s, tag)) tag = u->senior;
        else {
            for (const world::Relation& x : s.campaign.relations)
                if (x.type == "personal_union" && x.a == tag) {
                    const std::string senior = x.b;
                    const auto top = s.courts.find(senior);
                    if (top == s.courts.end() || top->second.ruler == 0 || !s.characters.count(top->second.ruler) || !s.characters.at(top->second.ruler).alive()) break;
                    if (auto old = s.characters.find(s.courts[tag].ruler); !keep_alive && old != s.characters.end() && old->second.alive()) old->second.death = s.today;
                    if (unite_crowns(s, tag, senior, "personal", "la corona passa al sovrano dell'unione").ok) return top->second.ruler;
                    break;
                }
        }
    }
    auto cit = s.courts.find(tag);
    const world::Nation* n = s.campaign.nation(tag);
    if (cit == s.courts.end() || !n) return 0;
    Court& court = cit->second;
    bool crisis = false;
    if (auto old = s.characters.find(court.ruler); !keep_alive && old != s.characters.end() && old->second.alive()) old->second.death = s.today;
    const std::string old_name = s.characters.count(court.ruler) ? s.characters.at(court.ruler).name : std::string("?");
    Rng rng = Rng::stream(s.seed, "succession:" + tag, s.today);
    std::uint64_t next = first_valid(s, succession_line(s, r, tag));
    const NameTradition& t = r.tradition_of(*n);
    std::string how;
    if (next != 0) {
        const Character& c = s.characters.at(next);
        how = "sale al trono " + c.name + " (" + relation_to_ruler(s, c) + ", " + std::to_string(age_of(s, c)) + " anni)";
    } else {
        // No valid heir: an election (elective states) or a crisis that brings a relative of the house.
        Character c;
        c.nation = tag;
        c.sex = 'm';
        c.given = pick(t.male, rng);
        const bool elective = court.law == "elective";
        if (elective) {
            Dynasty d{"dyn_" + tag + "_" + std::to_string(s.next_character_id), pick(t.houses, rng), tag, true};
            s.dynasties[d.id] = d;
            c.dynasty = d.id;
            c.name = full_name(t, c.given, d.name);
            c.birth = day_of_year(s.date().year - rng.range(r.elective_head_min, r.elective_head_max), rng);
            c.note = "eletto durante la partita (personaggio generato)";
        } else {
            const auto old = s.characters.find(court.ruler);
            c.dynasty = old != s.characters.end() ? old->second.dynasty : "dyn_" + tag;
            c.name = member_name(s, r, *n, c.given, c.dynasty, nullptr, 'm', false);
            const auto d = s.dynasties.find(c.dynasty);
            if (d == s.dynasties.end() || d->second.name.empty()) c.name += " (parente di " + old_name + ")";
            c.birth = day_of_year(s.date().year - rng.range(r.generated_ruler_min, r.generated_ruler_max), rng);
            c.note = "scelto in una crisi di successione (personaggio generato)";
        }
        c.traits = pick_traits(r, rng);
        next = add_character(s, c).id;
        crisis = !elective;
        how = elective ? "viene eletto " + s.characters.at(next).name : "crisi di successione: nessun erede valido, la corte sceglie " + s.characters.at(next).name;
        log_court(s, tag, elective ? "election" : "succession_crisis", n->name + ": " + how);
    }
    // Phase 3.1: the record of the succession, and the claim of the house that reigns now.
    const std::uint64_t ruler_before = court.ruler;
    const std::string dynasty_before = s.characters.count(ruler_before) ? s.characters.at(ruler_before).dynasty : std::string();
    court.ruler = next;
    court.heir = 0;
    court.reign_start = s.today;
    {
        const std::string claim = crisis ? "crisis" : (court.law == "elective" && how.starts_with("viene eletto")) ? "elected" : "lawful";
        if (claim != "lawful") court.dynastic_legitimacy = -1;  // set again from the rules; a lawful heir keeps the house's claim
        if (claim != "lawful" || court.claim.empty()) court.claim = claim;
        const std::string dynasty_after = s.characters.at(next).dynasty;
        PoliticalEvent e;
        e.state = tag;
        e.kind = "succession";
        e.ruler_before = ruler_before;
        e.ruler_after = next;
        e.dynasty_before = dynasty_before;
        e.dynasty_after = dynasty_after;
        e.government_before = e.government_after = s.identities.count(tag) ? s.identities.at(tag).government : 0;
        e.cause = reason;
        e.consequences = {how};
        record_political_event(s, std::move(e));
        // A house with no living member left has ended: the state does not.
        if (!dynasty_before.empty() && dynasty_before != dynasty_after) {
            const bool alive = std::any_of(s.characters.begin(), s.characters.end(), [&](const auto& kv) { return kv.second.dynasty == dynasty_before && kv.second.alive(); });
            if (auto d = s.dynasties.find(dynasty_before); !alive && d != s.dynasties.end() && d->second.extinct == 0) {
                d->second.extinct = s.today;
                PoliticalEvent x;
                x.state = tag;
                x.kind = "dynasty_extinct";
                x.dynasty_before = dynasty_before;
                x.dynasty_after = dynasty_after;
                x.ruler_before = ruler_before;
                x.ruler_after = next;
                x.cause = "nessun membro vivente della casa";
                x.consequences = {"lo Stato continua con un'altra casa"};
                record_political_event(s, std::move(x));
            }
        }
    }
    if (court.law != "elective") court.heir = first_valid(s, succession_line(s, r, tag));
    if (court.heir == 0 && court.law != "elective") {
        Rng heir_rng = Rng::stream(s.seed, "heir:" + tag, s.today);
        // A crowned adult with no family in the game has a brother or a child, said as generated.
        if (age_of(s, s.characters.at(next)) >= 16) generate_heir(s, r, *n, heir_rng, false);
    }
    mirror_head(s, tag);
    log_court(s, tag, "succession", n->name + ": " + reason + "; " + how);
    after_succession(s, r, tag, next, crisis);
    return next;
}

void install_dynasties(Simulation& simulation, const DynastyRules& rules) {
    GameState& s = simulation.state();
    if (s.courts.empty()) build_courts(s, rules);
    s.dynasty_rules = std::make_shared<const DynastyRules>(rules);
    install_succession(simulation, s.dynasty_rules);
    simulation.add_system("dynasty_life", Phase::Yearly, [rules](GameState& st, Rng& rng) { yearly(st, rules, rng); });
    // A documented end of reign is now a succession; the dataset's record is kept.
    simulation.on_event("reign_end", [rules](GameState& st, const ScheduledEvent& e) {
        for (world::Nation& n : st.campaign.nations) {
            if (n.tag != e.subject) continue;
            if (union_of(st, n.tag)) continue;  // E4.5.1: its throne has another sovereign now, who does not end with that reign
            if (auto c = st.characters.find(st.courts[n.tag].ruler); c != st.characters.end() && c->second.historical) c->second.death = st.today;
            n.head.notes = "regno terminato il " + format_it(st.date()) + " secondo i dati dello scenario";
            n.head.reign_end = format_iso(st.date()).substr(0, 4);
            succeed(st, rules, n.tag, e.text);
            st.log.push_back({st.today, "reign_end", n.tag, n.name + ": " + e.text});
        }
    });
}

}  // namespace aeternum::sim

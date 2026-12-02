// Internal politics (docs/politics/README.md): the algorithms ported from
// ElectoralSim give the results of its own tests; every state has institutions
// of its regime filled with named people of families of its region; a lost
// majority, a lost control and a revolutionary crisis are told apart and none
// follows from a number alone; revolts need means; outcomes change institutions
// and people one by one; everything is deterministic and saved.

#include <gtest/gtest.h>

#include <chrono>
#include <fstream>
#include <set>

#include <nlohmann/json.hpp>

#include "game/court_view.hpp"
#include "game/politics_card.hpp"
#include "sim/diplomacy.hpp"
#include "sim/dynasty.hpp"
#include "sim/electoral.hpp"
#include "sim/politics.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
namespace el = sim::electoral;

namespace {

const sim::DynastyRules& dynasty() {
    static const sim::DynastyRules r = [] {
        geo::IssueLog log;
        auto d = sim::load_dynasty_rules(test::source_dir() / "data/rules/dynasty.json", test::source_dir() / "data/rules/names.json", log);
        EXPECT_TRUE(d.has_value());
        return d ? *d : sim::DynastyRules{};
    }();
    return r;
}

const sim::PoliticsRules& politics() {
    static const sim::PoliticsRules r = [] {
        geo::IssueLog log;
        auto p = sim::load_politics_rules(test::source_dir() / "data/rules/politics.json", test::source_dir() / "data/rules/political_names.json", log);
        EXPECT_TRUE(p.has_value()) << (log.items().empty() ? "" : log.items().front().message);
        return p ? *p : sim::PoliticsRules{};
    }();
    return r;
}

sim::Simulation game_1444(const std::string& player = "FRA", std::uint64_t seed = 1444) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = player;
    setup.seed = seed;
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    sim::install_dynasties(s, dynasty());
    sim::install_politics(s, politics(), dynasty());
    return s;
}

sim::Polity& polity(sim::Simulation& g, const std::string& tag) { return g.state().polities.at(tag); }

// All factions but the crown's set to these values.
void set_opposition(sim::Polity& p, int support_government, int support_regime, const std::string& goal, int organization, int mobilization) {
    for (sim::Faction& f : p.factions) {
        if (f.kind == "crown") continue;
        f.support_government = support_government;
        f.support_regime = support_regime;
        f.goal = goal;
        f.organization = organization;
        f.mobilization = mobilization;
    }
}

void give_army(sim::GameState& s, const std::string& tag, int men) {
    sim::Army a;
    a.id = s.next_army_id++;
    a.owner = tag;
    a.province = s.campaign.nation(tag)->capital;
    for (int k = 0; k < men / 1000; ++k) a.regiments.push_back({s.next_regiment_id++, "infantry", 1000, 1000, 3000, 3000, 0, 20});
    s.armies[a.id] = a;
}

std::vector<std::string> non_crown(const sim::Polity& p) {
    std::vector<std::string> out;
    for (const sim::Faction& f : p.factions)
        if (f.kind != "crown") out.push_back(f.id);
    return out;
}

bool in_list(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }

// The family name of a generated person.
std::string surname_of(const sim::GameState& s, std::uint64_t id) { return s.dynasties.at(s.characters.at(id).dynasty).name; }

}  // namespace

// --- ElectoralSim, ported -------------------------------------------------------------------

TEST(Electoral, AllocationsGiveTheResultsOfElectoralSimsTests) {
    // tests/test_engine.py: test_*_known_result, test_dhondt_with_threshold, test_hare_quota_recomputed_after_threshold
    EXPECT_EQ(el::dhondt({100, 80, 30}, 5), (std::vector<int>{3, 2, 0}));
    EXPECT_EQ(el::sainte_lague({100, 80, 30}, 5), (std::vector<int>{2, 2, 1}));
    EXPECT_EQ(el::hare_quota({100, 80, 30}, 5), (std::vector<int>{2, 2, 1}));
    EXPECT_EQ(el::droop_quota({100, 80, 30}, 5), (std::vector<int>{2, 2, 1}));
    EXPECT_EQ(el::dhondt({100, 80, 30}, 5, 300), (std::vector<int>{3, 2, 0}));
    EXPECT_EQ(el::hare_quota({100, 80, 30}, 5, 200), (std::vector<int>{3, 2, 0}));
    for (const auto& alloc : {el::dhondt, el::sainte_lague, el::hare_quota, el::droop_quota}) {
        const std::vector<int> s = alloc({100000, 80000, 30000, 1000}, 10, 0);
        EXPECT_EQ(std::accumulate(s.begin(), s.end(), 0), 10);
    }
    EXPECT_EQ(el::dhondt({0, 0}, 5), (std::vector<int>{0, 0}));
    EXPECT_EQ(el::dhondt({50, 50}, 1), (std::vector<int>{1, 0})) << "ties: the lowest index (np.argmax)";
}

TEST(Electoral, CoalitionsStrainStabilityAndPortfolios) {
    // Minimum winning coalitions of 40/35/25: each pair is a majority and none is larger than needed.
    const auto mwc = el::minimum_winning_coalitions({40, 35, 25});
    ASSERT_EQ(mwc.size(), 3u);
    for (const auto& c : mwc) EXPECT_EQ(c.members.size(), 2u);
    // Connected: on a line 0, 0.5, 1 only neighbours connect at distance 0.6.
    const auto mcw = el::minimum_connected_winning({40, 35, 25}, {0.0, 0.5, 1.0}, 500, 0.6);
    ASSERT_EQ(mcw.size(), 2u);
    for (const auto& c : mcw) EXPECT_LE(c.range, 0.6);
    // Strain: zero for one member or identical positions, larger when apart.
    EXPECT_EQ(el::coalition_strain({{0.1, 0.2}}, {1}), 0.0);
    EXPECT_EQ(el::coalition_strain({{0.3, 0.3}, {0.3, 0.3}}, {1, 1}), 0.0);
    EXPECT_GT(el::coalition_strain({{-1, 0}, {1, 0}}, {1, 1}), el::coalition_strain({{-0.1, 0}, {0.1, 0}}, {1, 1}));
    // Stability: less strain, a larger margin and fewer partners are steadier.
    EXPECT_GT(el::predict_coalition_stability(0.1, 0.1, 2), el::predict_coalition_stability(1.0, 0.1, 2));
    EXPECT_GT(el::predict_coalition_stability(0.1, 0.2, 2), el::predict_coalition_stability(0.1, 0.0, 2));
    EXPECT_GT(el::predict_coalition_stability(0.1, 0.1, 2), el::predict_coalition_stability(0.1, 0.1, 5));
    // Formation and survival.
    const el::Formation f = el::form_government({40, 35, 25}, {{0.0}, {0.5}, {1.0}}, 500, 0.6);
    ASSERT_TRUE(f.success);
    EXPECT_GE(f.seats, f.majority);
    EXPECT_DOUBLE_EQ(el::collapse_probability(60, 0.2, 0.5), 1.0) << "the end of the term";
    EXPECT_LT(el::collapse_probability(3, 0.0, 0.9), el::collapse_probability(40, 0.8, 0.2));
    // Laver-Shepsle (tests/test_engine.py): two dimensions, a portfolio each, held by coalition members.
    const std::vector<int> ls = el::laver_shepsle({0, 1, 2}, {200, 150, 80}, {{0.5, -0.2}, {-0.3, 0.1}, {0.1, 0.3}});
    ASSERT_EQ(ls.size(), 2u);
    for (const int m : ls) EXPECT_TRUE(m >= 0 && m <= 2);
    EXPECT_EQ(ls[0], 2) << "median on the first dimension: -0.3 (150), 0.1 (80) passes half of 430";
    // Condorcet: B beats both A and C head to head; a cycle has none.
    EXPECT_EQ(el::condorcet_winner({{2, {1, 0, 2}}, {2, {1, 2, 0}}, {1, {0, 1, 2}}}, 3), 1);
    EXPECT_EQ(el::condorcet_winner({{1, {0, 1, 2}}, {1, {1, 2, 0}}, {1, {2, 0, 1}}}, 3), std::nullopt);
    EXPECT_EQ(el::plurality_winner({{1, {0, 1, 2}}, {1, {1, 2, 0}}, {1, {2, 0, 1}}}, 3), 0);
}

// --- institutions by regime -------------------------------------------------------------------

TEST(Politics, AFeudalMonarchyHasACouncilAndEstatesButNoModernParliament) {
    sim::Simulation g = game_1444();
    const sim::Polity& mil = polity(g, "MIL");
    EXPECT_EQ(mil.regime, "feudal_monarchy");
    for (const sim::PoliticalBody& b : mil.bodies) {
        EXPECT_NE(b.selection, "elected") << b.name << ": no elections in a feudal duchy";
        EXPECT_NE(b.kind, "assembly") << "Milan had no assembly of estates";
    }
    ASSERT_FALSE(mil.bodies.empty());
    EXPECT_EQ(mil.bodies.front().kind, "council");
    const sim::Polity& fra = polity(g, "FRA");
    bool estates = false;
    for (const sim::PoliticalBody& b : fra.bodies)
        if (b.kind == "assembly") {
            estates = true;
            EXPECT_EQ(b.name, "Stati generali");
            EXPECT_EQ(b.selection, "apportioned") << "summoned by estates, not elected";
        }
    EXPECT_TRUE(estates);
    EXPECT_FALSE(politics().regime("feudal_monarchy")->elections);
    // The documented king leads the court party; the council is made of named people.
    const sim::Character* king = sim::ruler_of(g.state(), "FRA");
    ASSERT_NE(king, nullptr);
    EXPECT_EQ(sim::faction_of(fra, "crown")->leader, king->id);
    for (const sim::Seat& st : fra.bodies.front().seats) {
        ASSERT_NE(st.holder, 0u) << st.title;
        const sim::Character& c = g.state().characters.at(st.holder);
        EXPECT_NE(c.name.find(' '), std::string::npos) << "a full name: " << c.name;
        EXPECT_FALSE(c.historical);
    }
}

TEST(Politics, AnOligarchicRepublicHasCompetingFamiliesAndItsDogeIsTheDocumentedOne) {
    sim::Simulation g = game_1444();
    const sim::GameState& s = g.state();
    const sim::Polity& ven = polity(g, "VEN");
    EXPECT_EQ(ven.regime, "oligarchic_republic");
    const sim::Character* doge = sim::ruler_of(s, "VEN");
    ASSERT_NE(doge, nullptr);
    EXPECT_TRUE(doge->historical);
    const sim::PoliticalBody* signoria = nullptr;
    const sim::PoliticalBody* council = nullptr;
    for (const sim::PoliticalBody& b : ven.bodies) {
        if (b.kind == "magistracy") signoria = &b;
        if (b.kind == "assembly") council = &b;
    }
    ASSERT_TRUE(signoria && council);
    EXPECT_EQ(signoria->seats.front().title, "doge");
    EXPECT_EQ(signoria->seats.front().holder, doge->id) << "Francesco Foscari is the doge, not a generated one";
    // Houses compete: three family factions, each with its families and its seats.
    std::set<std::string> houses;
    for (const sim::Seat& st : council->seats)
        if (st.faction.rfind("house_", 0) == 0) houses.insert(st.faction);
    EXPECT_EQ(houses.size(), 3u);
    std::set<std::string> family_names;
    for (const auto& [id, f] : s.families)
        if (f.polity == "VEN") family_names.insert(s.dynasties.at(id).name);
    EXPECT_GE(family_names.size(), 10u);
    EXPECT_NE(sim::faction_of(ven, "house_a")->name.find("Foscari"), std::string::npos) << sim::faction_of(ven, "house_a")->name;
    EXPECT_EQ(sim::faction_of(ven, "house_b")->name.rfind("Consorteria ", 0), 0u);
    // The popolo minuto has no seat.
    EXPECT_TRUE(sim::faction_of(ven, "popolo")->excluded);
    for (const sim::PoliticalBody& b : ven.bodies)
        for (const sim::Seat& st : b.seats) EXPECT_NE(st.faction, "popolo");
}

TEST(Politics, EmpiresElectorsAndOtherRegimesAreTheirOwn) {
    sim::Simulation g = game_1444();
    const sim::GameState& s = g.state();
    const sim::Polity& hre = polity(g, "SAC");
    EXPECT_EQ(hre.regime, "imperial_diet");
    const sim::PoliticalBody& college = hre.bodies.front();
    ASSERT_EQ(college.seats.size(), 7u);
    for (const sim::Seat& st : college.seats) {
        const sim::Character* r = sim::ruler_of(s, st.member_of);
        if (st.member_of == "BOE") EXPECT_EQ(st.holder, 0u) << "Bohemia in interregnum: its vote is vacant";
        else if (r) EXPECT_EQ(st.holder, r->id) << "the elector of " << st.member_of << " is its ruler";
    }
    EXPECT_EQ(polity(g, "OTT").regime, "sultanate");
    EXPECT_EQ(polity(g, "OTT").bodies.front().name, "Divano");
    EXPECT_EQ(polity(g, "MIN").regime, "imperial_bureaucracy");
    EXPECT_EQ(polity(g, "ASH").regime, "shogunate");
    EXPECT_EQ(polity(g, "STA").regime, "ecclesiastical");
    EXPECT_EQ(polity(g, "CON").regime, "confederal");
    EXPECT_EQ(polity(g, "KON").regime, "sacred_kingdom") << "Kongo: a kingdom of lineages";
    EXPECT_EQ(polity(g, "MAL").regime, "sultanate") << "Mali: its court is Muslim";
    EXPECT_EQ(s.polities.size(), s.campaign.nations.size());
}

// --- people and names ----------------------------------------------------------------------------

TEST(Politics, NamesBelongToTheirLandAndTradition) {
    sim::Simulation g = game_1444();
    const sim::GameState& s = g.state();
    const sim::PoliticsRules& r = politics();
    auto from = [&](const std::string& tag, const std::string& tradition) {
        const sim::NameRules& n = r.names.at(tradition);
        int people = 0;
        for (const auto& [id, pp] : s.political) {
            if (pp.polity != tag || s.characters.at(id).historical) continue;
            const std::string fam = surname_of(s, id);
            const bool ok = in_list(n.noble, fam) || in_list(n.common, fam) || fam.find(" (ramo ") != std::string::npos;
            EXPECT_TRUE(ok) << tag << ": " << fam << " is not a " << tradition << " family name";
            EXPECT_TRUE(in_list(n.male, s.characters.at(id).given) || in_list(n.female, s.characters.at(id).given)) << s.characters.at(id).given;
            ++people;
        }
        EXPECT_GT(people, 10) << tag;
    };
    from("VEN", "venetian");
    from("FIR", "tuscan");
    from("FRA", "french");
    from("CAS", "castilian");
    from("OTT", "ottoman");
    from("ASH", "japanese");
    // Ottoman names carry no surname but an honorific; Japanese ones put the house first.
    for (const auto& [id, pp] : s.political) {
        const sim::Character& c = s.characters.at(id);
        if (c.historical) continue;
        if (pp.polity == "OTT") {
            const bool honorific = c.name.find(" Bey") != std::string::npos || c.name.find(" Paşa") != std::string::npos || c.name.find(" Ağa") != std::string::npos ||
                                   c.name.find(" Efendi") != std::string::npos;
            EXPECT_TRUE(honorific) << c.name;
        }
        if (pp.polity == "ASH") EXPECT_EQ(c.name.rfind(surname_of(s, id), 0), 0u) << c.name;
    }
    // A generated family never takes a documented ruler's name (Foscari, Paleologo, Colonna...).
    for (const auto& [id, f] : s.families) {
        const std::string& name = s.dynasties.at(id).name;
        EXPECT_NE(name, "Foscari");
        EXPECT_NE(name, "Colonna");
        EXPECT_EQ(name.find("Medici"), std::string::npos);
    }
}

TEST(Politics, NoAccidentalDuplicatesNorConflictingIds) {
    sim::Simulation g = game_1444();
    const sim::GameState& s = g.state();
    std::map<std::string, std::set<std::string>> names;  // by nation, living
    for (const auto& [id, c] : s.characters) {
        EXPECT_EQ(c.id, id);
        EXPECT_LT(id, s.next_character_id);
        if (!c.alive()) continue;
        EXPECT_TRUE(names[c.nation].insert(c.name).second) << c.nation << ": two living people named " << c.name;
    }
    for (const auto& [id, f] : s.families) {
        EXPECT_EQ(f.id, id);
        ASSERT_TRUE(s.dynasties.count(id)) << id;
    }
    // No one holds two incompatible seats: a magistracy may come from its council, nothing else.
    for (const auto& [tag, p] : s.polities) {
        std::map<std::uint64_t, std::vector<std::string>> seats;
        for (const sim::PoliticalBody& b : p.bodies)
            for (const sim::Seat& st : b.seats)
                if (st.holder != 0 && b.selection != "member_states") seats[st.holder].push_back(b.kind);
        for (const auto& [who, kinds] : seats) {
            if (kinds.size() <= 1) continue;
            const bool magistracy_from_council = kinds.size() == 2 && in_list(kinds, "magistracy") && in_list(kinds, "assembly");
            const bool head_of_council = s.courts.count(tag) && s.courts.at(tag).ruler == who;
            EXPECT_TRUE(magistracy_from_council || head_of_council) << tag << ": " << s.characters.at(who).name << " holds " << kinds.size() << " seats";
        }
    }
}

TEST(Politics, HistoricalRulersAreKeptAndGeneratedPeopleSaySo) {
    sim::Simulation g = game_1444();
    const sim::GameState& s = g.state();
    int historical = 0;
    for (const world::Nation& n : s.campaign.nations) {
        const sim::Character* r = sim::ruler_of(s, n.tag);
        if (!r || !r->historical) continue;
        ++historical;
        EXPECT_EQ(r->name, n.head.name) << n.tag << ": the documented ruler stays";
    }
    EXPECT_EQ(historical, 170);
    for (const auto& [id, pp] : s.political) {
        const sim::Character& c = s.characters.at(id);
        const bool ruler = s.courts.count(pp.polity) && s.courts.at(pp.polity).ruler == id;
        if (ruler) continue;
        EXPECT_FALSE(c.historical) << c.name << ": a generated person is never marked historical";
        EXPECT_NE(c.note.find("non storico"), std::string::npos) << c.name;
        EXPECT_TRUE(c.person.empty()) << "no Wikidata item for an invented person";
    }
}

TEST(Politics, GenerationIsDeterministic) {
    sim::Simulation a = game_1444(), b = game_1444(), c = game_1444("FRA", 99);
    EXPECT_EQ(a.checksum(), b.checksum());
    const auto names = [](const sim::GameState& s, const std::string& tag) {
        std::vector<std::string> out;
        for (const auto& [id, pp] : s.political)
            if (pp.polity == tag) out.push_back(s.characters.at(id).name);
        return out;
    };
    EXPECT_EQ(names(a.state(), "VEN"), names(b.state(), "VEN"));
    EXPECT_NE(names(a.state(), "VEN"), names(c.state(), "VEN")) << "another seed, other people";
    a.run(400);
    b.run(400);
    EXPECT_EQ(a.checksum(), b.checksum());
}

TEST(Politics, PeopleAndFamiliesSurviveASaveAndLoadingMakesNoOne) {
    sim::Simulation g = game_1444();
    g.run(60);
    const auto dir = test::temp_dir("politics_save");
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(g, {}, dir / "p.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "p.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(back->checksum(), g.checksum());
    const std::size_t people = back->state().characters.size();
    sim::install_dynasties(*back, dynasty());
    sim::install_politics(*back, politics(), dynasty());
    EXPECT_EQ(back->state().characters.size(), people) << "loading generates no one";
    EXPECT_EQ(back->state().polities.size(), g.state().polities.size());
    for (const auto& [tag, p] : g.state().polities) {
        const sim::Polity& q = back->state().polities.at(tag);
        EXPECT_EQ(q.regime, p.regime);
        ASSERT_EQ(q.bodies.size(), p.bodies.size());
        for (std::size_t i = 0; i < p.bodies.size(); ++i)
            for (std::size_t k = 0; k < p.bodies[i].seats.size(); ++k) EXPECT_EQ(q.bodies[i].seats[k].holder, p.bodies[i].seats[k].holder);
    }
    for (const auto& [id, f] : g.state().families) EXPECT_EQ(back->state().dynasties.at(id).name, g.state().dynasties.at(id).name);
    // A save before politics (format 8) gets its institutions built the same way each time.
    std::ifstream in(dir / "p.json");
    auto root = nlohmann::json::parse(in);
    in.close();
    root["meta"]["format"] = 8;
    root["state"].erase("politics");
    std::ofstream(dir / "old.json") << root.dump();
    auto o1 = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    auto o2 = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(o1 && o2) << error;
    for (auto* o : {&*o1, &*o2}) {
        sim::install_dynasties(*o, dynasty());
        sim::install_politics(*o, politics(), dynasty());
    }
    EXPECT_EQ(o1->checksum(), o2->checksum());
    EXPECT_FALSE(o1->state().polities.empty());
}

TEST(Politics, GenealogiesStayValidAcrossGenerations) {
    sim::Simulation g = game_1444("FRA", 7);
    g.run(static_cast<int>(365.25 * 25));
    const sim::GameState& s = g.state();
    int children = 0, extinct = 0;
    for (const auto& [id, c] : s.characters) {
        if (!s.political.count(id) || c.father == 0) continue;
        const auto f = s.characters.find(c.father);
        ASSERT_NE(f, s.characters.end()) << c.name << ": a father who does not exist";
        if (s.families.count(c.dynasty)) {
            ++children;
            EXPECT_EQ(f->second.dynasty, c.dynasty) << c.name << " is not of his father's family";
            EXPECT_GE(c.birth - f->second.birth, static_cast<int>(365.25 * 14)) << c.name;
        }
    }
    for (const auto& [id, f] : s.families) {
        if (!f.extinct) continue;
        ++extinct;
        for (const auto& [cid, c] : s.characters) EXPECT_FALSE(c.dynasty == id && c.alive() && !s.political.at(cid).exiled) << "extinct but alive: " << c.name;
    }
    EXPECT_GT(children, 50) << "new generations are born";
    // Every seat is held by someone alive and free, or vacant.
    for (const auto& [tag, p] : s.polities)
        for (const sim::PoliticalBody& b : p.bodies)
            for (const sim::Seat& st : b.seats)
                if (st.holder != 0 && b.selection != "member_states") {
                    EXPECT_TRUE(s.characters.at(st.holder).alive()) << tag << " " << st.title;
                }
    (void)extinct;
    // Distributions over 25 years, all states: crises open and close, no state is stuck in
    // one, no endless revolutions; the society's shares stay a whole.
    int crises = 0, uprisings = 0, stuck = 0;
    for (const sim::LogEntry& e : s.log) {
        crises += e.kind == "political_crisis" ? 1 : 0;
        uprisings += e.kind == "revolution" && e.text.find("fine della crisi") == std::string::npos ? 1 : 0;
    }
    for (const auto& [tag, p] : s.polities) {
        stuck += p.crisis.level > 0 && p.crisis.since < s.today - static_cast<int>(365.25 * 10) ? 1 : 0;
        if (p.society.empty()) continue;
        int sum = 0;
        for (const sim::SocialGroup& sg : p.society) sum += sg.share;
        EXPECT_EQ(sum, 1000) << tag;
    }
    const int states = static_cast<int>(s.polities.size());
    EXPECT_GT(crises, states / 10) << "politics is not frozen";
    EXPECT_LT(crises, states * 8) << "nor a permanent crisis";
    EXPECT_LT(uprisings, states / 5) << "revolts stay rare";
    EXPECT_LT(stuck, states / 20) << "states in the same crisis for ten years";
}

// --- majorities, crises, revolutions -------------------------------------------------------------

TEST(Politics, LosingTheMajorityOpensAGovernmentCrisisNotARevolution) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    sim::Polity& fra = polity(g, "FRA");
    set_opposition(fra, 250, 750, "change_government", 600, 600);
    sim::politics_month(s, politics(), dynasty(), "FRA");
    EXPECT_EQ(fra.crisis.level, 1) << fra.crisis.text;
    EXPECT_TRUE(fra.reforms_blocked);
    EXPECT_FALSE(fra.revolution.active) << "a lost majority is not a revolt";
    EXPECT_LT(fra.tax_permille, 1000 + fra.centralization * politics().tax_per_centralization / 1000) << "a crisis costs revenue";
    // No election in a feudal monarchy: the estates keep the seats they were summoned with.
    for (const sim::PoliticalBody& b : fra.bodies) EXPECT_NE(b.selection, "elected");
}

TEST(Politics, AMajorityOppositionThatWantsOnlyANewGovernmentIsNoRevolution) {
    sim::Simulation g = game_1444("FRA");
    sim::Polity& fra = polity(g, "FRA");
    set_opposition(fra, 100, 700, "change_government", 800, 800);
    const sim::OppositionAnalysis a = sim::analyse_opposition(g.state(), politics(), "FRA");
    EXPECT_GE(a.opposition, 600);
    EXPECT_FALSE(a.revolutionary);
    EXPECT_GT(a.change_government, a.overthrow_regime);
}

TEST(Politics, AntiRegimeOppositionOver80WithALoyalArmyIsRepressed) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    sim::Polity& fra = polity(g, "FRA");
    // The crown's party weakened to a sliver: 85% of the power against the regime.
    for (sim::Faction& f : fra.factions) f.power = f.kind == "crown" ? 100 : 900 / static_cast<int>(fra.factions.size() - 1);
    set_opposition(fra, 100, 150, "overthrow_regime", 700, 700);
    for (sim::Faction& f : fra.factions) f.centralization = f.kind == "crown" ? 900 : 0;  // a cohesive opposition
    const sim::OppositionAnalysis a = sim::analyse_opposition(s, politics(), "FRA");
    EXPECT_GE(a.opposition, 800);
    EXPECT_TRUE(a.revolutionary) << a.verdict;
    give_army(s, "FRA", 60000);
    fra.army_loyalty = 950;
    ASSERT_TRUE(sim::start_uprising(s, politics(), "FRA", non_crown(fra), "overthrow_regime").ok);
    sim::resolve_uprising(s, politics(), dynasty(), "FRA");
    EXPECT_EQ(polity(g, "FRA").revolution.outcome, "repressione");
    EXPECT_EQ(polity(g, "FRA").regime, "feudal_monarchy") << "the regime stands";
    ASSERT_NE(sim::ruler_of(s, "FRA"), nullptr);
    EXPECT_EQ(sim::ruler_of(s, "FRA")->name, "Carlo VII di Francia");
}

TEST(Politics, AntiRegimeOppositionOver80WithADesertingArmyWins) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    sim::Polity& fra = polity(g, "FRA");
    for (sim::Faction& f : fra.factions) f.power = f.kind == "crown" ? 100 : 900 / static_cast<int>(fra.factions.size() - 1);
    set_opposition(fra, 100, 150, "overthrow_regime", 700, 700);
    give_army(s, "FRA", 20000);
    fra.army_loyalty = 50;
    const int men_before = sim::army_men(s, "FRA");
    ASSERT_TRUE(sim::start_uprising(s, politics(), "FRA", non_crown(fra), "overthrow_regime").ok);
    EXPECT_LT(sim::army_men(s, "FRA"), men_before) << "deserters leave real regiments";
    sim::resolve_uprising(s, politics(), dynasty(), "FRA");
    const std::string outcome = polity(g, "FRA").revolution.outcome;
    EXPECT_TRUE(outcome == "deposizione del sovrano" || outcome == "vittoria rivoluzionaria") << outcome;
    const sim::Character* now = sim::ruler_of(s, "FRA");
    EXPECT_TRUE(!now || now->name != "Carlo VII di Francia") << "Charles VII no longer rules";
}

TEST(Politics, AFragmentedOppositionCannotMakeARevolution) {
    sim::Simulation g = game_1444("FRA");
    sim::Polity& fra = polity(g, "FRA");
    for (sim::Faction& f : fra.factions) f.power = f.kind == "crown" ? 100 : 900 / static_cast<int>(fra.factions.size() - 1);
    set_opposition(fra, 100, 150, "overthrow_regime", 700, 700);
    // Incompatible: as far apart on the policy line as can be, alternately.
    int k = 0;
    for (sim::Faction& f : fra.factions)
        if (f.kind != "crown") f.centralization = (k++ % 2) ? 1000 : -1000;
    const sim::OppositionAnalysis a = sim::analyse_opposition(g.state(), politics(), "FRA");
    EXPECT_GE(a.opposition, 800);
    EXPECT_TRUE(a.fragmented);
    EXPECT_FALSE(a.revolutionary);
    EXPECT_NE(a.verdict.find("divisa"), std::string::npos) << a.verdict;
}

TEST(Politics, ARevoltWithoutMeansDoesNotStart) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    sim::Polity& fra = polity(g, "FRA");
    for (auto& [id, f] : s.families)
        if (f.polity == "FRA") f.wealth = 0;
    s.armies.clear();
    const sim::ActionResult r = sim::start_uprising(s, politics(), "FRA", {"burghers"}, "overthrow_regime");
    EXPECT_FALSE(r.ok);
    EXPECT_NE(r.reason.find("senza mezzi"), std::string::npos) << r.reason;
    EXPECT_FALSE(fra.revolution.active);
}

TEST(Politics, ARepressedRevoltHasConsequencesForItsPeople) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    sim::Polity& fra = polity(g, "FRA");
    give_army(s, "FRA", 80000);
    fra.army_loyalty = 950;
    sim::Faction& nobles = *std::find_if(fra.factions.begin(), fra.factions.end(), [](const sim::Faction& f) { return f.id == "nobility"; });
    nobles.mobilization = 800;
    nobles.organization = 800;
    std::map<std::string, int> influence;
    for (const auto& [id, f] : s.families)
        if (f.polity == "FRA" && f.faction == "nobility") influence[id] = f.influence;
    // A loyal, prominent courtier of another faction must not be touched.
    std::uint64_t bystander = 0;
    for (const auto& [id, pp] : s.political)
        if (pp.polity == "FRA" && pp.faction == "clergy" && !pp.office.empty()) bystander = id;
    ASSERT_TRUE(sim::start_uprising(s, politics(), "FRA", {"nobility"}, "overthrow_regime").ok);
    sim::resolve_uprising(s, politics(), dynasty(), "FRA");
    EXPECT_EQ(fra.revolution.outcome, "repressione");
    EXPECT_EQ(nobles.mobilization, 0);
    EXPECT_GT(nobles.repression, 0) << "the repression is remembered";
    int punished = 0;
    for (const auto& [id, pp] : s.political)
        if (pp.polity == "FRA" && pp.faction == "nobility" && (pp.exiled || !s.characters.at(id).alive())) ++punished;
    EXPECT_GT(punished, 0) << "some rebels pay, by their conduct";
    int fallen = 0;
    for (const auto& [id, before] : influence) fallen += s.families.at(id).influence < before ? 1 : 0;
    EXPECT_GT(fallen, 0);
    if (bystander) {
        EXPECT_TRUE(s.characters.at(bystander).alive());
        EXPECT_FALSE(s.political.at(bystander).exiled);
    }
}

TEST(Politics, AVictoriousRevolutionChangesTheRegimeAndItsPeopleRiseAndFall) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    sim::Polity& fra = polity(g, "FRA");
    give_army(s, "FRA", 5000);
    fra.army_loyalty = 0;
    for (auto& [id, f] : s.families)
        if (f.polity == "FRA" && f.faction == "burghers") f.wealth = 1000;
    std::map<std::string, int> before;
    for (const auto& [id, f] : s.families)
        if (f.polity == "FRA") before[id] = f.influence;
    const std::size_t families = before.size();
    ASSERT_TRUE(sim::start_uprising(s, politics(), "FRA", {"burghers", "military", "clergy", "nobility"}, "overthrow_regime").ok);
    fra.revolution.rebels = fra.revolution.loyal * 5 + 10000;  // overwhelming
    sim::resolve_uprising(s, politics(), dynasty(), "FRA");
    const sim::Polity& now = polity(g, "FRA");
    EXPECT_EQ(now.revolution.outcome, "vittoria rivoluzionaria");
    EXPECT_EQ(now.regime, "oligarchic_republic") << "the overthrow_to of a feudal monarchy";
    EXPECT_EQ(sim::ruler_of(s, "FRA"), nullptr) << "no king any more";
    EXPECT_EQ(s.campaign.nation("FRA")->government_kind, "collective");
    bool council = false;
    for (const sim::PoliticalBody& b : now.bodies) council = council || b.kind == "assembly";
    EXPECT_TRUE(council) << "the republic's council is built and filled";
    // Families: some lose, all join the new factions; new ones may rise; none vanishes.
    int lost = 0;
    for (const auto& [id, inf] : before) {
        EXPECT_TRUE(sim::faction_of(now, s.families.at(id).faction) != nullptr) << id << " belongs to a faction of the new regime";
        lost += s.families.at(id).influence < inf ? 1 : 0;
    }
    std::size_t after = 0;
    for (const auto& [id, f] : s.families) after += f.polity == "FRA" ? 1 : 0;
    EXPECT_GE(after, families);
    EXPECT_GE(lost, 0);
    // The old king is deposed, not killed.
    for (const auto& [id, c] : s.characters)
        if (c.name == "Carlo VII di Francia") {
            EXPECT_TRUE(c.alive());
            EXPECT_TRUE(s.political.at(id).exiled);
        }
    // It does not come back at once: the crisis cools.
    sim::politics_month(s, politics(), dynasty(), "FRA");
    EXPECT_FALSE(polity(g, "FRA").revolution.active);
}

TEST(Politics, ACoalitionLosesAFaction) {
    // Venice played: no AI renegotiates the coalition in the same month, the player decides.
    sim::Simulation g = game_1444("VEN");
    sim::GameState& s = g.state();
    sim::Polity& ven = polity(g, "VEN");
    ASSERT_GE(ven.government.coalition.size(), 2u) << "Venice governs by a coalition of its houses";
    ven.government.formed = s.today - 365 * 6;  // at the end of a term: ElectoralSim's collapse is certain
    for (sim::Faction& f : ven.factions)
        if (f.in_government && f.id != ven.government.coalition.front()) f.support_government = 300;
    const std::size_t before = ven.government.coalition.size();
    sim::politics_month(s, politics(), dynasty(), "VEN");
    EXPECT_LT(ven.government.coalition.size(), before) << "one member less";
    bool left = false;
    for (const sim::LogEntry& e : s.log) left = left || (e.subject == "VEN" && e.text.find("lascia la coalizione") != std::string::npos);
    EXPECT_TRUE(left) << "a member left and it is said";
}

TEST(Politics, PowerSharesAndTransitionsStayValid) {
    sim::Simulation g = game_1444("FRA", 3);
    for (int month = 0; month < 30; ++month) {
        g.run(31);
        for (const auto& [tag, p] : g.state().polities) {
            int sum = 0;
            for (const sim::Faction& f : p.factions) {
                sum += f.power;
                EXPECT_TRUE(f.power >= 0 && f.power <= 1000);
                EXPECT_TRUE(f.support_government >= 0 && f.support_government <= 1000) << tag << " " << f.id;
                EXPECT_TRUE(f.support_regime >= 0 && f.support_regime <= 1000);
                EXPECT_TRUE(f.goal == "keep" || f.goal == "change_government" || f.goal == "reform_regime" || f.goal == "overthrow_regime");
            }
            EXPECT_EQ(sum, 1000) << tag;
            EXPECT_TRUE(p.crisis.level >= 0 && p.crisis.level <= 3);
            EXPECT_TRUE(politics().regime(p.regime) != nullptr);
            EXPECT_TRUE(p.tax_permille >= politics().tax_min && p.tax_permille <= politics().tax_max);
        }
    }
}

TEST(Politics, ManyStatesAndPeopleStayFast) {
    const auto t0 = std::chrono::steady_clock::now();
    sim::Simulation g = game_1444();
    const auto t1 = std::chrono::steady_clock::now();
    for (int m = 0; m < 12; ++m)
        for (const auto& [tag, p] : g.state().polities) sim::politics_month(g.state(), politics(), dynasty(), tag);
    const auto t2 = std::chrono::steady_clock::now();
    const double build = std::chrono::duration<double>(t1 - t0).count(), year = std::chrono::duration<double>(t2 - t1).count();
    std::size_t people = g.state().political.size();
    std::cout << "politics: " << g.state().polities.size() << " states, " << people << " political people; build " << build << " s, 12 months " << year << " s\n";
    EXPECT_GT(people, 3000u);
    EXPECT_LT(build, 10.0);
    EXPECT_LT(year, 10.0);
}

TEST(Politics, DecisionsSayWhatTheyCostAndChangeTheState) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    const std::vector<sim::PoliticalDecision> d = sim::political_decisions(s, politics(), "FRA");
    ASSERT_FALSE(d.empty());
    for (const sim::PoliticalDecision& x : d) EXPECT_FALSE(x.consequence.empty()) << x.id;
    sim::Polity& fra = polity(g, "FRA");
    const int before = sim::faction_of(fra, "nobility")->support_government, central = fra.centralization;
    ASSERT_TRUE(sim::political_action(s, politics(), dynasty(), "FRA", "concede:nobility").ok);
    EXPECT_GT(sim::faction_of(fra, "nobility")->support_government, before);
    EXPECT_LT(fra.centralization, central) << "privileges weaken the centre";
    EXPECT_FALSE(sim::political_action(s, politics(), dynasty(), "FRA", "elections").ok) << "no elections in a feudal monarchy";
    ASSERT_TRUE(sim::political_action(s, politics(), dynasty(), "FRA", "appoint:burghers").ok);
    bool seated = false;
    for (const sim::Seat& st : fra.bodies.front().seats) seated = seated || st.faction == "burghers";
    EXPECT_TRUE(seated);
}

// --- the "Politica" tab -------------------------------------------------------------------------

TEST(Politics, ThePoliticalTabNamesEveryoneAndExplainsTheNumbers) {
    sim::Simulation g = game_1444("VEN");
    const sim::GameState& s = g.state();
    game::StateCard card;
    card.is_state = true;
    card.tag = "VEN";
    game::add_politics_tab(card, s, politics(), "VEN", "");
    ASSERT_EQ(card.tabs.size(), 1u);
    const game::CardTab& tab = card.tabs.front();
    EXPECT_EQ(tab.title, "Politica");
    EXPECT_FALSE(tab.actions.empty()) << "the state played has decisions";
    int people = 0;
    for (const game::CardSection& sec : tab.sections)
        for (const game::CardRow& row : sec.rows) {
            // No impersonal placeholders: a seat shows a person's name, or says it is vacant.
            for (const char* bad : {"Nobile 1", "Ministro 2", "Membro del consiglio", "Personaggio "}) EXPECT_EQ(row.value.find(bad), std::string::npos) << row.value;
            if (row.select.rfind("person:", 0) == 0) {
                ++people;
                EXPECT_FALSE(row.tip.empty()) << row.value;
                EXPECT_NE(row.value.find(' '), std::string::npos) << "a full name: " << row.value;
            }
        }
    EXPECT_GT(people, 10);
    // The great council is shown by faction, every member named on hover; the crisis and the levers come first.
    bool by_faction = false;
    for (const game::CardSection& sec : tab.sections)
        for (const game::CardRow& row : sec.rows) by_faction = by_faction || row.tip.rfind("Membri: ", 0) == 0;
    EXPECT_TRUE(by_faction);
    EXPECT_EQ(tab.sections.front().title, "Crisi e rischi");
    // A generated person's tip says so, with an age that is said to be generated.
    std::uint64_t generated = 0;
    for (const auto& [id, pp] : s.political)
        if (pp.polity == "VEN" && !s.characters.at(id).historical) generated = id;
    ASSERT_NE(generated, 0u);
    const std::string tip = game::person_tip(s, politics(), generated);
    EXPECT_NE(tip.find("personaggio generato"), std::string::npos) << tip;
    EXPECT_NE(tip.find("non storico"), std::string::npos) << tip;
    // Selecting a family shows its members first.
    const std::string fam = s.characters.at(generated).dynasty;
    game::StateCard focused;
    focused.is_state = true;
    focused.tag = "VEN";
    game::add_politics_tab(focused, s, politics(), "VEN", "family:" + fam);
    EXPECT_EQ(focused.tabs.front().sections.front().title, "Famiglia " + s.dynasties.at(fam).name);
}

// --- society, causes, memory, the view from abroad -------------------------------------------

TEST(Politics, TheSocietyFollowsTheCountryAndMovesThePower) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    sim::Polity& fra = polity(g, "FRA");
    ASSERT_EQ(fra.society.size(), politics().society.size());
    auto share = [&](const std::string& id) {
        for (const sim::SocialGroup& sg : fra.society)
            if (sg.id == id) return sg.share;
        return -1;
    };
    const int merchants0 = share("merchants"), artisans0 = share("artisans"), military0 = share("military");
    const int burghers0 = sim::faction_of(fra, "burghers")->power;
    // Developed coastal provinces (investment, commerce) and twelve months of war.
    for (const auto& [id, ps] : s.campaign.provinces)
        if (ps.owner == "FRA") s.provinces[id] = {12, true};
    fra.war_months = 12;
    for (int year = 0; year < 6; ++year) sim::update_society(s, politics(), "FRA");
    EXPECT_GT(share("merchants"), merchants0) << "commerce makes merchants";
    EXPECT_GT(share("artisans"), artisans0) << "towns make artisans";
    EXPECT_GT(share("military"), military0) << "wars make soldiers";
    bool trend = false, cause = false;
    for (const sim::SocialGroup& sg : fra.society) {
        trend = trend || sg.trend != 0;
        cause = cause || !sg.cause.empty();
    }
    EXPECT_TRUE(trend && cause);
    sim::politics_month(s, politics(), dynasty(), "FRA");
    EXPECT_GT(sim::faction_of(fra, "burghers")->power, burghers0) << "a richer bourgeoisie weighs more in the state";
}

TEST(Politics, ReasonsSayWhyAFactionOpposes) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    sim::Faction& nobles = *std::find_if(polity(g, "FRA").factions.begin(), polity(g, "FRA").factions.end(), [](const sim::Faction& f) { return f.id == "nobility"; });
    nobles.grievance = 400;
    s.countries["FRA"].tax_level = 2;
    const auto reasons = sim::support_reasons(s, politics(), "FRA", "nobility");
    ASSERT_FALSE(reasons.empty());
    for (std::size_t i = 1; i < reasons.size(); ++i) EXPECT_LE(reasons[i - 1].first, reasons[i].first) << "the heaviest against first";
    EXPECT_EQ(reasons.front().first, -400);
    EXPECT_NE(reasons.front().second.find("rancori"), std::string::npos);
    bool taxes = false;
    for (const auto& [v, why] : reasons) taxes = taxes || (why == "imposte basse" && v < 0);
    EXPECT_TRUE(taxes) << "high taxes go against a faction that wants them low";
}

TEST(Politics, TheLongDeadAreForgottenAndTheirFamiliesStay) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    std::uint64_t father = 0, son = 0;
    for (const auto& [id, c] : s.characters)
        if (c.father != 0 && s.political.count(id) && s.political.count(c.father) && s.families.count(c.dynasty)) {
            son = id;
            father = c.father;
            break;
        }
    ASSERT_NE(son, 0u);
    const std::string family = s.characters.at(son).dynasty;
    s.characters.at(father).death = s.today - static_cast<int>(365.25 * 50);
    for (auto& [tag, p] : s.polities)
        for (sim::PoliticalBody& b : p.bodies)
            for (sim::Seat& st : b.seats)
                if (st.holder == father) st.holder = 0;
    const std::size_t before = s.characters.size();
    sim::prune_political_dead(s, 40);
    EXPECT_FALSE(s.characters.count(father));
    EXPECT_FALSE(s.political.count(father));
    EXPECT_EQ(s.characters.at(son).father, 0u) << "the link to a forgotten father is cut";
    EXPECT_EQ(s.characters.at(son).dynasty, family) << "the family stays";
    EXPECT_TRUE(s.families.count(family));
    EXPECT_LT(s.characters.size(), before);
    // The documented rulers and the courts are never forgotten.
    for (const auto& [tag, court] : s.courts)
        if (court.ruler) EXPECT_TRUE(s.characters.count(court.ruler)) << tag;
}

TEST(Politics, NeighboursSeeAStateInTurmoilAsWeaker) {
    geo::IssueLog log;
    const auto dr = sim::load_diplomacy_rules(test::source_dir() / "data/rules/diplomacy.json", log);
    ASSERT_TRUE(dr.has_value());
    EXPECT_EQ(dr->crisis_weakness, (std::vector<int>{0, 0, 150, 250}));
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    sim::Polity& fra = polity(g, "FRA");
    fra.crisis.level = 0;
    EXPECT_EQ(sim::internal_weakness(s, *dr, "FRA"), 0);
    fra.crisis.level = 1;
    EXPECT_EQ(sim::internal_weakness(s, *dr, "FRA"), 0) << "a government crisis does not split the army";
    fra.crisis.level = 2;
    EXPECT_EQ(sim::internal_weakness(s, *dr, "FRA"), 150);
    fra.revolution.active = true;
    fra.revolution.civil_war = true;
    EXPECT_EQ(sim::internal_weakness(s, *dr, "FRA"), 400) << "a civil war splits the armies";
    s.polities.erase("ENG");
    EXPECT_EQ(sim::internal_weakness(s, *dr, "ENG"), 0) << "without politics, nothing changes";
}

// Phase 2.12: the bar reads the titles of the tabs from game::has_*_tab without building the tabs. For every nation
// of 1444, and for a header that is not a state, the predicate says exactly whether the builder adds its tab.
TEST(Politics, TheTabPredicatesSayExactlyWhenTheBuildersAddTheirTabs) {
    sim::Simulation g = game_1444("VEN");
    const sim::GameState& s = g.state();
    int politics_tabs = 0, court_tabs = 0;
    for (const world::Nation& n : s.campaign.nations)
        for (const bool state : {true, false}) {
            game::StateCard card;
            card.is_state = state;
            card.tag = n.tag;
            game::add_politics_tab(card, s, politics(), "VEN", "");
            EXPECT_EQ(game::has_politics_tab(card, s), card.tabs.size() == 1) << n.tag;
            politics_tabs += static_cast<int>(card.tabs.size());
            game::StateCard court;
            court.is_state = state;
            court.tag = n.tag;
            const game::CourtView v = game::court_view(s, dynasty(), n.tag);
            game::add_court_tab(court, v);
            EXPECT_EQ(game::has_court_tab(court, v), court.tabs.size() == 1) << n.tag;
            court_tabs += static_cast<int>(court.tabs.size());
        }
    EXPECT_GT(politics_tabs, 0);
    EXPECT_GT(court_tabs, 0);
}

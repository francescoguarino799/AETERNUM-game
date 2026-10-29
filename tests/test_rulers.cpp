// Rulers of the 1444 scenario as names, not faces (docs/rulers.md): the identity
// comes from the dataset (Wikidata snapshot), the age is computed on the game's
// date and only when the documented birth date tells it, nothing unknown is
// filled in, a state without an identified ruler gets none, the identity
// survives a save (and old saves recover it), a generated successor is said to be
// generated, and none of this changes the simulation.

#include <gtest/gtest.h>

#include <fstream>
#include <set>

#include <nlohmann/json.hpp>

#include "game/court_view.hpp"
#include "game/ruler_identity.hpp"
#include "game/state_card.hpp"
#include "sim/dynasty.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"

using namespace aeternum;
namespace fs = std::filesystem;

namespace {

sim::DynastyRules dynasty_rules() {
    geo::IssueLog log;
    auto r = sim::load_dynasty_rules(test::source_dir() / "data/rules/dynasty.json", test::source_dir() / "data/rules/names.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::DynastyRules{};
}

world::Campaign world_campaign() {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    return c ? *c : world::Campaign{};
}

sim::Simulation world_game() {
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(world_campaign(), setup);
    sim::install_core_rules(s);
    sim::schedule_documented_events(s);
    sim::install_dynasties(s, dynasty_rules());
    return s;
}

bool contains(const std::vector<std::string>& lines, const std::string& text) {
    for (const std::string& l : lines)
        if (l.find(text) != std::string::npos) return true;
    return false;
}

}  // namespace

TEST(Rulers, AgeComesFromTheBirthDateAndTheGameDate) {
    const sim::Date jan{1444, 1, 1}, dec{1444, 12, 31};
    // A full date: the age changes on the birthday.
    EXPECT_EQ(game::documented_age("1389-09-27", "julian", jan), 54);
    EXPECT_EQ(game::documented_age("1389-09-27", "julian", sim::Date{1444, 9, 26}), 54);
    EXPECT_EQ(game::documented_age("1389-09-27", "julian", sim::Date{1444, 9, 27}), 55);
    EXPECT_EQ(game::documented_age("1389-09-27", "julian", dec), 55);
    // Only the month: known unless the game's date falls in that month.
    EXPECT_EQ(game::documented_age("1389-09", "julian", jan), 54);
    EXPECT_EQ(game::documented_age("1389-09", "julian", sim::Date{1444, 9, 15}), std::nullopt);
    EXPECT_EQ(game::documented_age("1389-09", "julian", sim::Date{1444, 10, 1}), 55);
    // Only the year: never a precision that is not there.
    EXPECT_EQ(game::documented_age("1389", "julian", jan), std::nullopt);
    EXPECT_EQ(game::documented_age("1389", "julian", sim::Date{1444, 6, 1}), std::nullopt);
    // A day Wikidata labels Gregorian before 1582 may be a Julian date: both readings must agree.
    EXPECT_EQ(game::documented_age("1424-10-31", "gregorian", jan), 19);
    EXPECT_EQ(game::documented_age("1424-10-31", "gregorian", sim::Date{1444, 10, 25}), std::nullopt);  // between the two readings
    // Nothing for no date, a malformed one, or a birth after the game's date.
    EXPECT_EQ(game::documented_age("", "", jan), std::nullopt);
    EXPECT_EQ(game::documented_age("1389-13-01", "julian", jan), std::nullopt);
    EXPECT_EQ(game::documented_age("1450-01-01", "julian", jan), std::nullopt);
}

TEST(Rulers, TooltipSaysNameAgeReligionCultureAndNeverGuesses) {
    sim::Simulation game = world_game();
    const sim::GameState& s = game.state();
    // Florence: Cosimo, a republic's de facto leader, 54 on 1 January 1444.
    const game::RulerIdentity fir = game::ruler_identity(s, "FIR");
    EXPECT_TRUE(fir.person);
    EXPECT_FALSE(fir.generated);
    EXPECT_EQ(fir.short_name, "Cosimo de' Medici");
    EXPECT_EQ(fir.full_name, "Cosimo di Giovanni de' Medici");
    EXPECT_EQ(fir.age, "Età: 54 anni");
    EXPECT_NE(fir.title.find("di fatto"), std::string::npos);
    const std::vector<std::string> lines = fir.tooltip();
    ASSERT_GE(lines.size(), 5u);
    EXPECT_EQ(lines.front(), "Cosimo di Giovanni de' Medici");
    EXPECT_TRUE(contains(lines, "Religione: "));
    EXPECT_TRUE(contains(lines, "Cultura: "));
    EXPECT_TRUE(contains(lines, "Wikidata Q48544"));
    // Every state: what is shown is documented or said unknown; no estimate, no face.
    int with_age = 0, persons = 0;
    for (const world::Nation& n : s.campaign.nations) {
        const game::RulerIdentity id = game::ruler_identity(s, n.tag);
        for (const std::string& l : id.tooltip()) {
            EXPECT_EQ(l.find("circa"), std::string::npos) << n.tag << ": " << l;
            EXPECT_EQ(l.find("stimat"), std::string::npos) << n.tag << ": " << l;
            EXPECT_EQ(l.find("itratto"), std::string::npos) << n.tag << ": " << l;
        }
        if (!id.person) {
            EXPECT_TRUE(n.head.empty()) << n.tag;
            EXPECT_TRUE(id.age.empty() && id.religion.empty()) << n.tag;
            continue;
        }
        ++persons;
        EXPECT_FALSE(id.short_name.empty()) << n.tag;
        EXPECT_EQ(id.religion, "Religione: " + (n.head.religion.empty() ? std::string("non documentata") : n.head.religion) +
                                   (n.head.religion_source == "office" ? " (dalla carica ricoperta)" : ""))
            << n.tag;
        EXPECT_EQ(id.culture, "Cultura: " + (n.head.culture.empty() ? std::string("non documentata") : n.head.culture)) << n.tag;
        const auto age = game::documented_age(n.head.birth, n.head.birth_calendar, s.date());
        if (age) {
            ++with_age;
            EXPECT_EQ(id.age, "Età: " + std::to_string(*age) + " anni") << n.tag;
        } else {
            EXPECT_EQ(id.age.find("Età: non determinabile") == 0 || id.age.find("Età: sconosciuta") == 0, true) << n.tag << ": " << id.age;
        }
    }
    EXPECT_EQ(persons, 170);
    EXPECT_GT(with_age, 50) << "full birth dates on the start date";
}

TEST(Rulers, AStateWithoutAnIdentifiedRulerSaysWhatGovernsIt) {
    sim::Simulation game = world_game();
    const sim::GameState& s = game.state();
    const game::RulerIdentity luc = game::ruler_identity(s, "LUC");
    EXPECT_FALSE(luc.person);
    EXPECT_EQ(luc.full_name, "Governo collegiale");
    EXPECT_EQ(luc.short_name, "Consiglio degli Anziani e gonfaloniere di giustizia") << "the office on the map, not a king";
    const game::RulerIdentity mali = game::ruler_identity(s, "MAL");
    EXPECT_FALSE(mali.person);
    EXPECT_EQ(mali.full_name, "Governante non identificato");
    EXPECT_TRUE(mali.short_name.empty()) << "nothing on the map";
    // The court tab and the scenario card say the same.
    const game::CourtView v = game::court_view(s, dynasty_rules(), "LUC");
    EXPECT_FALSE(v.ruler.has_value());
    ASSERT_TRUE(v.government.has_value());
    EXPECT_EQ(v.government->full_name, "Governo collegiale");
}

TEST(Rulers, EveryDocumentedRulerReignsOnTheStartDateAndIsAlive) {
    const world::Campaign c = world_campaign();
    const auto start = sim::parse_date(c.start_date);
    ASSERT_TRUE(start.has_value());
    std::set<std::string> kinds{"collective", "vacant", "disputed", "unidentified"};
    std::map<std::string, std::string> person_of;
    for (const world::Nation& n : c.nations) {
        if (n.head.empty()) {
            EXPECT_TRUE(kinds.count(n.government_kind)) << n.tag << ": " << n.government_kind;
            continue;
        }
        const world::RulerInfo& h = n.head;
        EXPECT_TRUE(n.government_kind.empty()) << n.tag;
        const int from = std::atoi(h.reign_start.substr(0, 4).c_str()), to = std::atoi(h.reign_end.substr(0, 4).c_str());
        if (!h.reign_start.empty()) EXPECT_LE(from, start->year) << n.tag;
        if (!h.reign_end.empty()) EXPECT_GE(to, start->year) << n.tag;
        if (!h.birth.empty()) EXPECT_LT(std::atoi(h.birth.substr(0, 4).c_str()), start->year) << n.tag << " born after the start";
        if (!h.death.empty()) EXPECT_GE(std::atoi(h.death.substr(0, 4).c_str()), start->year) << n.tag << " dead before the start";
        if (!h.birth.empty() && !h.reign_start.empty()) EXPECT_LE(std::atoi(h.birth.substr(0, 4).c_str()), from) << n.tag << " reigns before birth";
        if (!h.birth_calendar.empty()) EXPECT_TRUE(h.birth_calendar == "julian" || h.birth_calendar == "gregorian") << n.tag;
        // One Wikidata item is one person: when it rules two states, it is the same name.
        if (!h.wikidata.empty()) {
            EXPECT_EQ(h.wikidata[0], 'Q') << n.tag;
            const auto [it, fresh] = person_of.emplace(h.wikidata, h.name);
            if (!fresh) EXPECT_EQ(it->second, h.name) << n.tag << ": " << h.wikidata;
        }
    }
    // Florence is a republic led in fact by Cosimo, not a kingdom.
    const world::Nation* fir = c.nation("FIR");
    ASSERT_NE(fir, nullptr);
    EXPECT_EQ(fir->entity_type, "republic");
    EXPECT_TRUE(fir->head.de_facto);
    EXPECT_EQ(fir->head.wikidata, "Q48544");
    // Georgia in 1444: Vakhtang IV, not Alexander I who abdicated in 1442.
    ASSERT_NE(c.nation("GEO"), nullptr);
    EXPECT_EQ(c.nation("GEO")->head.wikidata, "Q1944912");
}

TEST(Rulers, IdentitySurvivesASaveAndOldSavesRecoverIt) {
    sim::Simulation game = world_game();
    const auto dir = test::temp_dir("rulers_save");
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(game, {}, dir / "r.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "r.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(back->checksum(), game.checksum());
    const sim::Character* a = sim::ruler_of(game.state(), "FIR");
    const sim::Character* b = sim::ruler_of(back->state(), "FIR");
    ASSERT_TRUE(a && b);
    EXPECT_EQ(b->person, a->person);
    EXPECT_EQ(b->full_name, a->full_name);
    EXPECT_EQ(b->birth_date, a->birth_date);
    EXPECT_EQ(game::ruler_identity(back->state(), "FIR").tooltip(), game::ruler_identity(game.state(), "FIR").tooltip());
    EXPECT_EQ(sim::ruler_of(back->state(), "LUC"), nullptr);
    // A save of format 7 has no identity: the scenario's, for the same ruler.
    std::ifstream in(dir / "r.json");
    auto root = nlohmann::json::parse(in);
    in.close();
    root["meta"]["format"] = 7;
    for (auto& c : root["state"]["characters"]) {
        c.erase("identity");
        c["portrait"] = "p" + std::to_string(c["id"].get<std::uint64_t>()) + "_" + c["nation"].get<std::string>();
    }
    for (auto& [tag, n] : root["state"]["nations"].items()) n["head"].erase("identity");
    std::ofstream(dir / "old.json") << root.dump();
    auto old = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(old.has_value()) << error;
    const sim::Character* o = sim::ruler_of(old->state(), "FIR");
    ASSERT_NE(o, nullptr);
    EXPECT_EQ(o->person, "Q48544");
    EXPECT_EQ(o->birth_date, "1389-09-27");
    EXPECT_EQ(old->state().campaign.nation("FIR")->head.wikidata, "Q48544");
}

TEST(Rulers, AGeneratedSuccessorIsSaidToBeGeneratedAndTheRecordFollows) {
    sim::Simulation game = world_game();
    sim::GameState& s = game.state();
    ASSERT_NE(sim::ruler_of(s, "FRA"), nullptr);
    const std::uint64_t next = sim::succeed(s, dynasty_rules(), "FRA", "prova");
    ASSERT_NE(next, 0u);
    const game::RulerIdentity id = game::ruler_identity(s, "FRA");
    EXPECT_TRUE(id.person);
    EXPECT_TRUE(id.generated);
    EXPECT_EQ(id.short_name, s.characters.at(next).name);
    EXPECT_TRUE(contains(id.tooltip(), "generato"));
    // The scenario's record now names the successor, with nothing of Charles VII left on it.
    const world::Nation* fra = s.campaign.nation("FRA");
    EXPECT_EQ(fra->head.name, s.characters.at(next).name);
    EXPECT_TRUE(fra->head.wikidata.empty());
    EXPECT_TRUE(fra->head.birth.empty());
}

TEST(Rulers, TheDocumentedIdentityDoesNotChangeTheSimulation) {
    // The same game twice, one with every documented identity blanked: a year later the
    // simulation is the same (the identity is shown, it does not play).
    sim::Simulation a = world_game(), b = world_game();
    for (auto& [id, c] : b.state().characters) {
        c.person.clear();
        c.short_name.clear();
        c.full_name.clear();
        c.birth_date.clear();
        c.birth_calendar.clear();
        c.religion.clear();
        c.culture.clear();
    }
    EXPECT_EQ(a.checksum(), b.checksum());
    a.run(365);
    b.run(365);
    EXPECT_EQ(a.checksum(), b.checksum());
}

TEST(Rulers, NoPortraitIsLeftInTheGame) {
    const fs::path root = test::source_dir();
    for (const char* gone : {"assets/portraits", "data/portraits", "data/rules/portraits.json", "scripts/portraits", "src/game/portrait_painter.cpp", "docs/portraits.md"})
        EXPECT_FALSE(fs::exists(root / gone)) << gone;
    std::ifstream in(root / "data/rules/dynasty.json");
    const auto rules = nlohmann::json::parse(in);
    EXPECT_FALSE(rules.contains("portraits"));
}

// Phase 3.1 (docs/reports/phase-3.1/PHASE_3_1_REPORT.md): the state apart from its government, its house and its name.
// A change of government, of regime, of ruler, of house or of name never makes another state: the tag, the provinces
// and the relations stay; every change is a political event; the rules refuse the changes they do not allow and the
// ideologies of a later age; the national panel shows what the simulation holds.

#include <gtest/gtest.h>

#include <fstream>
#include <set>

#include <nlohmann/json.hpp>

#include "game/politics_card.hpp"
#include "save_test_support.hpp"
#include "sim/dynasty.hpp"
#include "sim/engine.hpp"
#include "sim/politics.hpp"
#include "sim/save.hpp"
#include "sim/statehood.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;

namespace {

const fs::path kRepo = test::source_dir();

const sim::DynastyRules& dynasty() {
    static const sim::DynastyRules r = [] {
        geo::IssueLog log;
        auto d = sim::load_dynasty_rules(kRepo / "data/rules/dynasty.json", kRepo / "data/rules/names.json", log);
        EXPECT_TRUE(d.has_value());
        return d ? *d : sim::DynastyRules{};
    }();
    return r;
}

const sim::PoliticsRules& politics() {
    static const sim::PoliticsRules r = [] {
        geo::IssueLog log;
        auto p = sim::load_politics_rules(kRepo / "data/rules/politics.json", kRepo / "data/rules/political_names.json", log);
        EXPECT_TRUE(p.has_value());
        return p ? *p : sim::PoliticsRules{};
    }();
    return r;
}

std::shared_ptr<const sim::StatehoodRules> statehood() {
    static const std::shared_ptr<const sim::StatehoodRules> r = [] {
        geo::IssueLog log;
        auto s = sim::load_statehood_rules(kRepo / "data/rules/statehood.json", &politics(), log);
        EXPECT_TRUE(s.has_value()) << (log.items().empty() ? "" : log.items().front().message);
        return std::make_shared<const sim::StatehoodRules>(s ? *s : sim::StatehoodRules{});
    }();
    return r;
}

sim::Simulation game_1444(const std::string& player = "FRA") {
    geo::IssueLog log;
    auto c = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = player;
    setup.seed = 1444;
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    sim::install_dynasties(s, dynasty());
    sim::install_politics(s, politics(), dynasty());
    sim::install_statehood(s, statehood());
    return s;
}

// What must not move when only the government, the regime, the ruler, the house or the name change.
struct Fixed {
    std::map<std::string, std::string> owners;
    std::vector<std::string> relations;
    std::size_t treaties = 0;
};
Fixed fixed(const sim::GameState& s) {
    Fixed f;
    for (const auto& [id, p] : s.campaign.provinces) f.owners[id] = p.owner;
    for (const world::Relation& r : s.campaign.relations) f.relations.push_back(r.type + ":" + r.a + ":" + r.b);
    f.treaties = s.treaties.size();
    return f;
}
void expect_same(const Fixed& a, const Fixed& b) {
    EXPECT_EQ(a.owners, b.owners) << "provinces";
    EXPECT_EQ(a.relations, b.relations) << "relations";
    EXPECT_EQ(a.treaties, b.treaties) << "treaties";
}

// The state ready for a change of regime that asks for a crisis (or for none).
void set_politics(sim::GameState& s, const std::string& tag, int legitimacy, int crisis) {
    sim::Polity& p = s.polities.at(tag);
    p.legitimacy = legitimacy;
    p.crisis.level = crisis;
    p.revolution.active = false;
    if (auto c = s.countries.find(tag); c != s.countries.end()) c->second.stability = 0;  // no economy in these games: stability 0
}

std::size_t events_of(const sim::GameState& s, const std::string& tag, const std::string& kind) {
    std::size_t n = 0;
    for (const sim::PoliticalEvent& e : s.political_events) n += e.state == tag && e.kind == kind ? 1 : 0;
    return n;
}

const game::CardSection* section(const game::CardTab& tab, const std::string& title) {
    for (const game::CardSection& s : tab.sections)
        if (s.title == title) return &s;
    return nullptr;
}
const game::CardRow* row(const game::CardSection& sec, const std::string& label) {
    for (const game::CardRow& r : sec.rows)
        if (r.label == label) return &r;
    return nullptr;
}

}  // namespace

// --- rules ----------------------------------------------------------------------------------------------------------

TEST(Statehood, RulesClassifyEveryRegimeAndRefuseAnUnclassifiedOne) {
    const sim::StatehoodRules& r = *statehood();
    for (const auto& [id, regime] : politics().regimes) {
        const sim::RegimeInfo* i = r.regime(id);
        ASSERT_NE(i, nullptr) << id;
        EXPECT_TRUE(i->family == "monarchy" || i->family == "republic" || i->family == "other") << id;
    }
    // The forms of government of the brief (theocracy: ecclesiastical; confederation: confederal).
    for (const char* id : {"feudal_monarchy", "absolute_monarchy", "constitutional_monarchy", "elective_monarchy", "mercantile_republic", "oligarchic_republic",
                           "aristocratic_republic", "constitutional_republic", "parliamentary_republic", "ecclesiastical", "confederal", "military_government", "tribal_government",
                           "revolutionary_republic", "provisional_government"})
        EXPECT_NE(r.regime(id), nullptr) << id;
    for (const sim::TransitionRule& t : r.transitions) EXPECT_NE(r.regime(t.to), nullptr) << t.id;
    // A regime of politics.json with no class in statehood.json: the rules are refused.
    sim::PoliticsRules more = politics();
    more.regimes["unknown_regime"] = more.regimes.begin()->second;
    more.regimes["unknown_regime"].id = "unknown_regime";
    geo::IssueLog log;
    EXPECT_FALSE(sim::load_statehood_rules(kRepo / "data/rules/statehood.json", &more, log).has_value());
}

TEST(Statehood, NoRegimeAddedByThePhaseIsGivenToAStateOf1444) {
    const sim::Simulation g = game_1444();
    for (const auto& [tag, p] : g.state().polities) {
        const sim::RegimeInfo* i = statehood()->regime(p.regime);
        ASSERT_NE(i, nullptr) << tag << " " << p.regime;
        EXPECT_TRUE(i->documented_1444) << tag << ": " << p.regime;
    }
}

// 15. Every existing nation has its identity: tag, official name, a short name only when it can be read from the name.
TEST(Statehood, EveryNationOf1444HasItsIdentity) {
    const sim::Simulation g = game_1444();
    const sim::GameState& s = g.state();
    ASSERT_EQ(s.identities.size(), s.campaign.nations.size());
    std::set<std::uint64_t> governments;
    for (const world::Nation& n : s.campaign.nations) {
        const sim::StateIdentity* id = sim::identity_of(s, n.tag);
        ASSERT_NE(id, nullptr) << n.tag;
        ASSERT_EQ(id->names.size(), 1u) << n.tag;
        EXPECT_EQ(id->names.front().official, n.name);
        EXPECT_EQ(id->names.front().from, 0);
        EXPECT_EQ(id->symbol, n.entity_id);
        EXPECT_NE(id->government, 0u);
        EXPECT_TRUE(governments.insert(id->government).second) << "one government per state";
        if (!id->short_name.empty()) EXPECT_NE(n.name.find(id->short_name), std::string::npos) << "derived from the name, never invented";
        EXPECT_EQ(sim::existence(s, n.tag) == "dissolved", false);
    }
    const sim::StateIdentity& fra = *sim::identity_of(s, "FRA");
    EXPECT_EQ(fra.short_name, "Francia");
    EXPECT_TRUE(fra.short_derived);
    EXPECT_EQ(fra.title, "regno");
    EXPECT_EQ(fra.ideology, "monarchic_tradition");
    EXPECT_EQ(sim::identity_of(s, "VEN")->short_name, "Venezia");
}

// --- the government, the regime, the ruler, the house ---------------------------------------------------------------

// 1. A new government of the same state: a new id, the same tag, regime, provinces and relations.
TEST(Statehood, ANewGovernmentIsTheSameState) {
    sim::Simulation g = game_1444("VEN");
    sim::GameState& s = g.state();
    const Fixed before = fixed(s);
    const std::uint64_t gov = s.identities.at("VEN").government;
    const std::string regime = s.polities.at("VEN").regime;
    sim::replace_government(s, politics(), dynasty(), "VEN", "prova");
    EXPECT_NE(s.identities.at("VEN").government, gov);
    EXPECT_EQ(s.identities.at("VEN").government_since, s.today);
    EXPECT_EQ(s.polities.at("VEN").regime, regime);
    ASSERT_FALSE(s.political_events.empty());
    const sim::PoliticalEvent& e = s.political_events.back();
    EXPECT_EQ(e.kind, "government");
    EXPECT_EQ(e.state, "VEN");
    EXPECT_EQ(e.government_before, gov);
    EXPECT_EQ(e.government_after, s.identities.at("VEN").government);
    expect_same(before, fixed(s));
}

// 2. A monarchy becomes a republic: the same state (tag, provinces, relations), a new regime, a new government, a new
// name made from its known short name, the old name kept in the history. 7, 8, 9, 10, 11, 12.
TEST(Statehood, AMonarchyBecomesARepublicAndStaysTheSameState) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    ASSERT_EQ(s.polities.at("FRA").regime, "feudal_monarchy");
    const Fixed before = fixed(s);
    const std::uint64_t gov = s.identities.at("FRA").government;
    set_politics(s, "FRA", 300, 2);
    const sim::ActionResult r = sim::apply_transition(s, *statehood(), politics(), dynasty(), "FRA", "republic", "prova");
    ASSERT_TRUE(r.ok) << r.reason;
    const sim::StateIdentity& id = s.identities.at("FRA");
    EXPECT_EQ(s.polities.at("FRA").regime, "oligarchic_republic");
    EXPECT_NE(id.government, gov);
    EXPECT_EQ(s.campaign.nation("FRA")->name, "Repubblica di Francia");
    EXPECT_EQ(id.short_name, "Francia") << "8. the short name stays";
    EXPECT_EQ(id.title, "repubblica");
    ASSERT_EQ(id.names.size(), 2u);
    EXPECT_EQ(id.names.front().official, "Regno di Francia");
    EXPECT_EQ(id.ideology, "custom") << "monarchic tradition is not a republic's";
    EXPECT_EQ(sim::succession_method(s, *statehood(), "FRA"), statehood()->regime("oligarchic_republic")->succession) << "no throne: the regime's way";
    EXPECT_GE(events_of(s, "FRA", "regime"), 1u);
    EXPECT_EQ(events_of(s, "FRA", "rename"), 1u);
    EXPECT_EQ(events_of(s, "FRA", "ideology"), 1u);
    EXPECT_GE(events_of(s, "FRA", "government"), 1u) << "the head deposed";
    EXPECT_EQ(sim::existence(s, "FRA"), "exists");
    expect_same(before, fixed(s));
    EXPECT_NE(s.campaign.nation("FRA"), nullptr) << "12. the tag";
}

// 3. A republic changes its orientation: open councils, then closed ones, without a crisis and without a new name.
TEST(Statehood, ARepublicOpensAndClosesItsCouncils) {
    sim::Simulation g = game_1444("VEN");
    sim::GameState& s = g.state();
    ASSERT_EQ(s.polities.at("VEN").regime, "oligarchic_republic");
    const std::string name = s.campaign.nation("VEN")->name;
    set_politics(s, "VEN", 700, 0);
    ASSERT_TRUE(sim::apply_transition(s, *statehood(), politics(), dynasty(), "VEN", "open_councils", "prova").ok);
    EXPECT_EQ(s.polities.at("VEN").regime, "mercantile_republic");
    set_politics(s, "VEN", 700, 0);
    ASSERT_TRUE(sim::apply_transition(s, *statehood(), politics(), dynasty(), "VEN", "close_councils", "prova").ok);
    EXPECT_EQ(s.polities.at("VEN").regime, "aristocratic_republic");
    EXPECT_EQ(s.campaign.nation("VEN")->name, name) << "the same family of regime: the name stays";
    EXPECT_EQ(events_of(s, "VEN", "rename"), 0u);
}

// 13. A change the rules do not allow is refused and changes nothing.
TEST(Statehood, ATransitionTheRulesDoNotAllowIsRefused) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    set_politics(s, "FRA", 900, 0);
    const std::size_t events = s.political_events.size();
    const sim::ActionResult no_crisis = sim::apply_transition(s, *statehood(), politics(), dynasty(), "FRA", "republic", "prova");
    EXPECT_FALSE(no_crisis.ok);
    EXPECT_FALSE(no_crisis.reason.empty());
    const sim::ActionResult too_early = sim::apply_transition(s, *statehood(), politics(), dynasty(), "FRA", "constitution", "prova");
    EXPECT_FALSE(too_early.ok);
    EXPECT_NE(too_early.reason.find("1600"), std::string::npos) << too_early.reason;
    EXPECT_FALSE(sim::apply_transition(s, *statehood(), politics(), dynasty(), "FRA", "open_councils", "prova").ok) << "not from a monarchy";
    EXPECT_FALSE(sim::apply_transition(s, *statehood(), politics(), dynasty(), "FRA", "nonsense", "prova").ok);
    EXPECT_EQ(s.polities.at("FRA").regime, "feudal_monarchy");
    EXPECT_EQ(s.political_events.size(), events);
}

// 14. An ideology of a later age is refused in 1444; one of the age and of the family is accepted.
TEST(Statehood, AnAnachronisticIdeologyIsRefused) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    for (const char* late : {"liberalism", "nationalism", "socialism", "communism", "fascism", "constitutionalism", "absolutism"}) {
        const sim::ActionResult r = sim::set_ideology(s, *statehood(), "FRA", late, "prova");
        EXPECT_FALSE(r.ok) << late;
        EXPECT_NE(r.reason.find("non disponibile prima"), std::string::npos) << late << ": " << r.reason;
    }
    EXPECT_FALSE(sim::set_ideology(s, *statehood(), "FRA", "civic_republicanism", "prova").ok) << "not a monarchy's";
    for (const sim::Ideology* i : sim::available_ideologies(*statehood(), 1444, "monarchy")) EXPECT_LE(i->from_year, 1444) << i->id;
    EXPECT_TRUE(sim::set_ideology(s, *statehood(), "VEN", "civic_republicanism", "prova").ok);
    EXPECT_EQ(s.identities.at("VEN").ideology, "civic_republicanism");
    EXPECT_EQ(events_of(s, "VEN", "ideology"), 1u);
}

// 6. The ruler is replaced: a new ruler of the same state, the government and the tag stay; recorded.
TEST(Statehood, ANewRulerReignsOverTheSameState) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    const Fixed before = fixed(s);
    const std::uint64_t ruler = s.courts.at("FRA").ruler;
    const std::uint64_t gov = s.identities.at("FRA").government;
    const std::uint64_t next = sim::succeed(s, dynasty(), "FRA", "prova");
    EXPECT_NE(next, ruler);
    EXPECT_EQ(s.courts.at("FRA").ruler, next);
    ASSERT_GE(events_of(s, "FRA", "succession"), 1u);
    const sim::PoliticalEvent* e = nullptr;
    for (const sim::PoliticalEvent& x : s.political_events)
        if (x.state == "FRA" && x.kind == "succession") e = &x;
    EXPECT_EQ(e->ruler_before, ruler);
    EXPECT_EQ(e->ruler_after, next);
    EXPECT_EQ(s.identities.at("FRA").government, gov) << "a succession under the same regime keeps the government";
    EXPECT_GE(sim::dynastic_legitimacy_of(s, *statehood(), "FRA"), 0);
    expect_same(before, fixed(s));
}

// 4. The reigning house dies out: the state goes on with another house; the house is marked extinct and recorded.
TEST(Statehood, AHouseDiesOutAndTheStateGoesOn) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    const Fixed before = fixed(s);
    sim::Court& court = s.courts.at("FRA");
    const std::string house = s.characters.at(court.ruler).dynasty;
    ASSERT_FALSE(house.empty());
    // Every other member of the house dead; an heir of another house designated.
    for (auto& [id, c] : s.characters)
        if (c.dynasty == house && id != court.ruler && c.alive()) c.death = s.today - 1;
    std::string other;
    for (const auto& [id, d] : s.dynasties)
        if (id != house) {
            other = id;
            break;
        }
    ASSERT_FALSE(other.empty());
    sim::Character heir;
    heir.id = s.next_character_id++;
    heir.nation = "FRA";
    heir.given = "Prova";
    heir.name = "Prova di altra casa";
    heir.dynasty = other;
    heir.sex = 'm';
    heir.birth = s.today - 30 * 365;
    s.characters[heir.id] = heir;
    ASSERT_TRUE(sim::set_succession_law(s, "FRA", "designated", "prova").ok);
    EXPECT_EQ(sim::succession_method(s, *statehood(), "FRA"), "designated");
    ASSERT_TRUE(sim::designate_heir(s, "FRA", heir.id).ok);
    EXPECT_EQ(sim::succeed(s, dynasty(), "FRA", "morte del sovrano"), heir.id);
    EXPECT_EQ(s.dynasties.at(house).extinct, s.today);
    EXPECT_EQ(events_of(s, "FRA", "dynasty_extinct"), 1u);
    EXPECT_EQ(events_of(s, "FRA", "institution"), 1u) << "the change of law";
    EXPECT_EQ(sim::existence(s, "FRA"), "exists");
    EXPECT_EQ(s.campaign.nation("FRA")->name, "Regno di Francia");
    expect_same(before, fixed(s));
}

// 5. A contested succession: the method says so while the contest runs.
TEST(Statehood, AContestedSuccessionIsShownAsContested) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    EXPECT_EQ(sim::succession_method(s, *statehood(), "FRA"), "primogeniture");
    sim::SuccessionContest c;
    c.claimant = s.courts.at("FRA").heir;
    c.cause = "prova";
    c.since = s.today;
    s.contests["FRA"] = c;
    EXPECT_EQ(sim::succession_method(s, *statehood(), "FRA"), "contested");
    game::StateCard card;
    card.is_state = true;
    card.tag = "FRA";
    game::add_politics_tab(card, s, politics(), "FRA", "", statehood().get());
    const game::CardSection* sec = section(card.tabs.front(), "Stato e governo");
    ASSERT_NE(sec, nullptr);
    ASSERT_NE(row(*sec, "Successione"), nullptr);
    EXPECT_NE(row(*sec, "Successione")->value.find("contestata"), std::string::npos);
}

// 7, 8. The official name changes, the short name and the tag stay; the old name in the history.
TEST(Statehood, ARenameKeepsTheShortNameAndTheTag) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    const Fixed before = fixed(s);
    ASSERT_TRUE(sim::rename_state(s, "FRA", "Regno di Francia e di Navarra", "", "", "prova").ok);
    EXPECT_EQ(s.campaign.nation("FRA")->name, "Regno di Francia e di Navarra");
    EXPECT_EQ(s.identities.at("FRA").short_name, "Francia");
    ASSERT_EQ(s.identities.at("FRA").names.size(), 2u);
    EXPECT_EQ(s.identities.at("FRA").names.back().from, s.today);
    EXPECT_FALSE(sim::rename_state(s, "FRA", "Regno di Francia e di Navarra", "", "", "prova").ok) << "the same name again";
    EXPECT_FALSE(sim::rename_state(s, "XXX", "Nessuno", "", "", "prova").ok);
    EXPECT_EQ(events_of(s, "FRA", "rename"), 1u);
    expect_same(before, fixed(s));
}

// --- the panel ------------------------------------------------------------------------------------------------------

// 17. The values of the panel are those of the simulation; the state played sees the changes it may decide, refused
// ones with the reason.
TEST(Statehood, ThePanelShowsWhatTheSimulationHolds) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    game::StateCard card;
    card.is_state = true;
    card.tag = "FRA";
    game::add_politics_tab(card, s, politics(), "FRA", "", statehood().get());
    ASSERT_EQ(card.tabs.size(), 1u);
    const game::CardTab& tab = card.tabs.front();
    const game::CardSection* sec = section(tab, "Stato e governo");
    ASSERT_NE(sec, nullptr);
    EXPECT_EQ(row(*sec, "Nome ufficiale")->value, s.campaign.nation("FRA")->name);
    EXPECT_EQ(row(*sec, "Nome breve")->value, s.identities.at("FRA").short_name);
    EXPECT_EQ(row(*sec, "Forma di governo")->value, statehood()->regime(s.polities.at("FRA").regime)->label);
    EXPECT_EQ(row(*sec, "Governo in carica")->value, "n. " + std::to_string(s.identities.at("FRA").government));
    EXPECT_EQ(row(*sec, "Ideologia")->value, statehood()->ideology(s.identities.at("FRA").ideology)->name);
    ASSERT_NE(row(*sec, "Legittimità dinastica"), nullptr);
    ASSERT_NE(section(tab, "Cronologia politica"), nullptr);
    std::set<std::string> offered;
    for (const game::CardAction& a : tab.actions)
        if (a.id.rfind("stc:", 0) == 0) {
            offered.insert(a.id.substr(4));
            const sim::ActionResult can = sim::can_transition(s, *statehood(), "FRA", a.id.substr(4));
            EXPECT_EQ(a.enabled, can.ok) << a.id;
            if (!a.enabled) EXPECT_EQ(a.reason, can.reason);
        }
    EXPECT_TRUE(offered.count("centralize"));
    EXPECT_FALSE(offered.count("coup")) << "a coup happens, it is not decided";
    // After a change, the chronology shows it.
    set_politics(s, "FRA", 300, 2);
    ASSERT_TRUE(sim::apply_transition(s, *statehood(), politics(), dynasty(), "FRA", "republic", "prova").ok);
    game::StateCard after;
    after.is_state = true;
    after.tag = "FRA";
    game::add_politics_tab(after, s, politics(), "FRA", "", statehood().get());
    const game::CardSection* chrono = section(after.tabs.front(), "Cronologia politica");
    ASSERT_NE(chrono, nullptr);
    EXPECT_GE(chrono->rows.size(), 3u);
    EXPECT_EQ(row(*section(after.tabs.front(), "Stato e governo"), "Nome ufficiale")->value, "Repubblica di Francia");
    // Another state's card: no decisions.
    game::StateCard other;
    other.is_state = true;
    other.tag = "VEN";
    game::add_politics_tab(other, s, politics(), "FRA", "", statehood().get());
    for (const game::CardAction& a : other.tabs.front().actions) EXPECT_NE(a.id.rfind("stc:", 0), 0u) << a.id;
}

// --- save -----------------------------------------------------------------------------------------------------------

TEST(Statehood, IdentitiesEventsAndNamesSurviveASave) {
    sim::Simulation g = game_1444("FRA");
    sim::GameState& s = g.state();
    set_politics(s, "FRA", 300, 2);
    ASSERT_TRUE(sim::apply_transition(s, *statehood(), politics(), dynasty(), "FRA", "republic", "prova").ok);
    ASSERT_TRUE(sim::set_ideology(s, *statehood(), "VEN", "civic_republicanism", "prova").ok);
    const auto dir = test::temp_dir("statehood_save");
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string error;
    sim::SaveMeta meta;
    meta.name = "Fase 3.1";
    ASSERT_TRUE(sim::write_save(g, meta, dir / "a.json", error)) << error;
    std::vector<std::string> warnings;
    auto b = sim::load_save(dir / "a.json", kRepo, error, warnings);
    ASSERT_TRUE(b.has_value()) << error;
    sim::install_core_rules(*b);
    sim::install_dynasties(*b, dynasty());
    sim::install_politics(*b, politics(), dynasty());
    sim::install_statehood(*b, statehood());
    const sim::GameState& y = b->state();
    EXPECT_EQ(y.campaign.nation("FRA")->name, "Repubblica di Francia");
    ASSERT_EQ(y.identities.size(), s.identities.size());
    EXPECT_EQ(y.identities.at("FRA").names.size(), 2u);
    EXPECT_EQ(y.identities.at("FRA").government, s.identities.at("FRA").government);
    EXPECT_EQ(y.identities.at("VEN").ideology, "civic_republicanism");
    ASSERT_EQ(y.political_events.size(), s.political_events.size());
    for (std::size_t k = 0; k < y.political_events.size(); ++k) {
        EXPECT_EQ(y.political_events[k].id, s.political_events[k].id);
        EXPECT_EQ(y.political_events[k].kind, s.political_events[k].kind);
        EXPECT_EQ(y.political_events[k].day, s.political_events[k].day);
        EXPECT_EQ(y.political_events[k].consequences, s.political_events[k].consequences);
    }
    EXPECT_EQ(y.next_government_id, s.next_government_id);
    EXPECT_EQ(y.next_political_event_id, s.next_political_event_id);
    EXPECT_EQ(y.courts.at("FRA").claim, s.courts.at("FRA").claim);

    // A save of format 27 (before the phase): loaded, converted, every state given its identity.
    json old;
    {
        std::ifstream in(dir / "a.json");
        in >> old;
    }
    old["meta"]["format"] = 27;
    old["state"].erase("statehood");
    for (auto& [tag, n] : old["state"]["nations"].items()) n.erase("name");
    test::reseal_save(old);
    {
        std::ofstream out(dir / "old.json");
        out << old.dump();
    }
    sim::SaveMeta read;
    warnings.clear();
    auto c = sim::load_save(dir / "old.json", kRepo, error, warnings, &read);
    ASSERT_TRUE(c.has_value()) << error;
    EXPECT_EQ(read.migrated_from, 27);
    sim::install_core_rules(*c);
    sim::install_dynasties(*c, dynasty());
    sim::install_politics(*c, politics(), dynasty());
    sim::install_statehood(*c, statehood());
    EXPECT_EQ(c->state().identities.size(), c->state().campaign.nations.size());
    EXPECT_EQ(c->state().campaign.nation("FRA")->name, "Regno di Francia") << "a save before the phase did not keep names";
}

// --- the engine and the AI ------------------------------------------------------------------------------------------

// 16. The whole engine with its AI runs a year with the phase in: identities for every state, the events valid, the
// determinism kept (two runs give the same state).
TEST(Statehood, TheEngineAndItsAiRunWithThePhase) {
    if (!fs::exists(kRepo / "data/geo/build/world.aegeo")) GTEST_SKIP() << "world map not imported";
    sim::EngineRules rules = sim::load_engine_rules(kRepo);
    ASSERT_TRUE(rules.statehood);
    std::string error;
    const auto map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map) << error;
    const auto graph = sim::build_engine_graph(*map, kRepo, rules);
    const auto run = [&]() {
        geo::IssueLog log;
        auto c = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
        sim::Setup setup;
        setup.scenario = "world_1444";
        setup.player = "VEN";
        setup.seed = 1444;
        auto s = std::make_unique<sim::Simulation>(std::move(*c), setup);
        sim::install_core_rules(*s);
        sim::schedule_documented_events(*s);
        (void)sim::install_engine_systems(*s, rules, &*map, graph);
        s->advance(365);
        return s;
    };
    const auto a = run();
    const sim::GameState& s = a->state();
    EXPECT_EQ(s.identities.size(), s.campaign.nations.size());
    std::set<std::uint64_t> ids;
    for (const sim::PoliticalEvent& e : s.political_events) {
        EXPECT_NE(s.campaign.nation(e.state), nullptr) << e.state;
        EXPECT_TRUE(ids.insert(e.id).second) << "event ids are unique";
        EXPECT_NE(e.day, 0);  // serial days before 1970 are negative
    }
    const auto b = run();
    EXPECT_EQ(a->checksum(), b->checksum());
    EXPECT_EQ(a->state().political_events.size(), b->state().political_events.size());
}

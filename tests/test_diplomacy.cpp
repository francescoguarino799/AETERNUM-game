// Diplomacy (docs/diplomacy.md): opinions from relations, religion, culture,
// borders and what happened in play; alliances by consent, gifts paid once,
// wars with their consequences and defensive allies, white peace by agreement
// and truces, the monthly systems running once a month however the days are
// advanced, the AI's choices deterministic and inside the player's rules, the
// save keeping all of it, and the panel and the top bar following the state.

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>

#include <nlohmann/json.hpp>

#include "game/diplomacy_card.hpp"
#include "game/economy_card.hpp"
#include "game/hud.hpp"
#include "sim/ai.hpp"
#include "sim/diplomacy.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;

namespace {

sim::DiplomacyRules diplomacy() {
    geo::IssueLog log;
    auto r = sim::load_diplomacy_rules(test::source_dir() / "data/rules/diplomacy.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::DiplomacyRules{};
}

sim::EconomyRules economy() {
    geo::IssueLog log;
    auto r = sim::load_economy_rules(test::source_dir() / "data/rules/economy.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::EconomyRules{};
}

sim::MilitaryRules military(const sim::EconomyRules& e) {
    geo::IssueLog log;
    auto r = sim::load_military_rules(test::source_dir() / "data/rules/military.json", log, &e);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::MilitaryRules{};
}

// Three states in a row, a1-a2 | b1-b2 | c1: AAA borders BBB, BBB borders CCC.
// AAA and BBB share religion and culture; CCC has another religion.
world::Campaign row_campaign() {
    world::Campaign c;
    c.start_date = "1444-01-01";
    auto nation = [](const char* tag, const char* name, const char* religion, const char* culture, const char* capital) {
        world::Nation n;
        n.tag = tag;
        n.name = name;
        n.religions = {religion};
        n.cultures = {culture};
        n.capital = capital;
        return n;
    };
    c.nations = {nation("AAA", "Alfa", "cattolica", "latina", "a1"), nation("BBB", "Beta", "cattolica", "latina", "b1"),
                 nation("CCC", "Gamma", "ortodossa", "greca", "c1")};
    for (const char* id : {"a1", "a2"}) c.provinces[id].owner = "AAA";
    for (const char* id : {"b1", "b2"}) c.provinces[id].owner = "BBB";
    c.provinces["c1"].owner = "CCC";
    return c;
}

std::shared_ptr<sim::MovementGraph> row_graph() {
    std::vector<std::string> ids = {"a1", "a2", "b1", "b2", "c1"};
    std::vector<geo::LonLat> points;
    for (int i = 0; i < 5; ++i) points.push_back({10.0 + i, 45.0});
    return std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(ids, points, {{0, 1}, {1, 2}, {2, 3}, {3, 4}}));
}

struct Row {
    sim::EconomyRules er = economy();
    sim::MilitaryRules mr = military(er);
    sim::DiplomacyRules dr = diplomacy();
    std::shared_ptr<sim::MovementGraph> graph = row_graph();
    sim::Simulation sim;
    explicit Row(const std::string& player = "AAA") : sim(row_campaign(), [&] {
        sim::Setup s;
        s.scenario = "test";
        s.player = player;
        return s;
    }()) {
        sim::install_economy(sim, er, nullptr);
        sim::install_military(sim, mr, graph);
        sim::install_diplomacy(sim, dr);
        for (auto& [tag, c] : sim.state().countries) c.treasury = 100 * sim::kDucat;
    }
    sim::GameState& s() { return sim.state(); }
};

bool logged(const sim::GameState& s, const std::string& kind, const std::string& subject = "") {
    return std::any_of(s.log.begin(), s.log.end(), [&](const sim::LogEntry& e) { return e.kind == kind && (subject.empty() || e.subject == subject); });
}

const game::CardTab* tab(const game::StateCard& c, const std::string& title) {
    for (const auto& t : c.tabs)
        if (t.title == title) return &t;
    return nullptr;
}

}  // namespace

TEST(Diplomacy, RulesLoadFromTheDataFile) {
    const sim::DiplomacyRules r = diplomacy();
    EXPECT_EQ(r.relation_opinion.at("alliance"), 60);
    EXPECT_EQ(r.relation_opinion.at("war"), -100);
    EXPECT_EQ(r.declaration_stability, -1000);
    EXPECT_EQ(r.gift_cost, 10 * sim::kDucat);
    EXPECT_GE(r.ai_every_months, 1);
    geo::IssueLog log;
    EXPECT_FALSE(sim::load_diplomacy_rules(test::source_dir() / "data/rules/missing.json", log).has_value());
}

TEST(Diplomacy, OpinionComesFromRelationsFaithBordersAndPlay) {
    Row w;
    sim::GameState& s = w.s();
    sim::Opinion o = sim::opinion(s, w.dr, w.graph.get(), "AAA", "BBB");
    EXPECT_EQ(o.total, w.dr.shared_religion + w.dr.shared_culture + w.dr.border);
    EXPECT_EQ(sim::opinion(s, w.dr, w.graph.get(), "AAA", "CCC").total, w.dr.different_religion) << "no common border";
    EXPECT_EQ(sim::opinion(s, w.dr, w.graph.get(), "BBB", "CCC").total, w.dr.different_religion + w.dr.border);
    s.campaign.relations.push_back({"alliance", "AAA", "BBB", "1444-01-01", "game", "", ""});
    EXPECT_EQ(sim::opinion(s, w.dr, w.graph.get(), "AAA", "BBB").total, 60 + w.dr.shared_religion + w.dr.shared_culture + w.dr.border);
    // What happens in play fades a little every month, once a month.
    sim::change_opinion(s, w.dr, "BBB", "AAA", 30);
    w.sim.run(31);  // 1 February: one monthly pass
    EXPECT_EQ(s.opinion_events.at("BBB>AAA"), 30 - w.dr.decay_monthly);
    w.sim.run(29);  // 1 March
    EXPECT_EQ(s.opinion_events.at("BBB>AAA"), 30 - 2 * w.dr.decay_monthly);
}

TEST(Diplomacy, MonthlySystemsRunOnceHoweverTheDaysAreAdvanced) {
    Row a, b;
    sim::change_opinion(a.s(), a.dr, "BBB", "AAA", 50);
    sim::change_opinion(b.s(), b.dr, "BBB", "AAA", 50);
    a.sim.run(120);
    for (int i = 0; i < 120; ++i) b.sim.run(1);
    EXPECT_EQ(a.s().opinion_events, b.s().opinion_events);
    EXPECT_EQ(a.s().opinion_events.at("BBB>AAA"), 50 - 3 * a.dr.decay_monthly) << "1 February, 1 March, 1 April: three monthly passes in 120 days";
    EXPECT_EQ(a.sim.checksum(), b.sim.checksum());
}

TEST(Diplomacy, AllianceNeedsConsentAndGivesAccess) {
    Row w;
    sim::GameState& s = w.s();
    // BBB likes AAA (+15 religion +10 culture -10 border = 15): below the 30 it needs.
    auto refused = sim::propose_alliance(s, w.dr, w.graph.get(), "AAA", "BBB");
    EXPECT_FALSE(refused.ok);
    EXPECT_NE(refused.reason.find("rifiuta"), std::string::npos) << refused.reason;
    EXPECT_FALSE(sim::can_enter(s, w.mr, "AAA", "b1"));
    ASSERT_TRUE(sim::send_gift(s, w.dr, "AAA", "BBB").ok);
    ASSERT_TRUE(sim::propose_alliance(s, w.dr, w.graph.get(), "AAA", "BBB").ok);
    EXPECT_TRUE(sim::allied(s, "AAA", "BBB"));
    EXPECT_TRUE(sim::can_enter(s, w.mr, "AAA", "b1")) << "an alliance opens the borders (military.json access)";
    EXPECT_TRUE(logged(s, "alliance", "AAA"));
    EXPECT_FALSE(sim::propose_alliance(s, w.dr, w.graph.get(), "AAA", "BBB").ok) << "already allied";
    // The player's state cannot be asked (no proposals to the player yet).
    EXPECT_FALSE(sim::can_propose_alliance(s, w.dr, w.graph.get(), "CCC", "AAA").ok);
    // Breaking it removes the relation and costs the other's goodwill.
    ASSERT_TRUE(sim::break_alliance(s, w.dr, "AAA", "BBB").ok);
    EXPECT_FALSE(sim::allied(s, "AAA", "BBB"));
    EXPECT_EQ(s.opinion_events.at("BBB>AAA"), w.dr.gift_opinion + w.dr.alliance_break_opinion);
}

TEST(Diplomacy, GiftIsPaidOnceAndHasALimit) {
    Row w;
    sim::GameState& s = w.s();
    const sim::Money before = s.countries.at("AAA").treasury;
    ASSERT_TRUE(sim::send_gift(s, w.dr, "AAA", "CCC").ok);
    EXPECT_EQ(s.countries.at("AAA").treasury, before - w.dr.gift_cost);
    EXPECT_EQ(s.opinion_events.at("CCC>AAA"), w.dr.gift_opinion);
    while (sim::can_send_gift(s, w.dr, "AAA", "CCC").ok) ASSERT_TRUE(sim::send_gift(s, w.dr, "AAA", "CCC").ok);
    EXPECT_EQ(s.opinion_events.at("CCC>AAA"), w.dr.gift_cap);
    EXPECT_NE(sim::can_send_gift(s, w.dr, "AAA", "CCC").reason.find("effetto"), std::string::npos);
    s.countries.at("BBB").treasury = 0;
    EXPECT_FALSE(sim::send_gift(s, w.dr, "BBB", "CCC").ok) << "no money, no gift";
}

TEST(Diplomacy, WarHasConsequencesAndCallsTheDefendersAllies) {
    Row w("");
    sim::GameState& s = w.s();
    s.campaign.relations.push_back({"alliance", "BBB", "CCC", "1444-01-01", "game", "", ""});
    const std::int64_t stability = s.countries.at("AAA").stability;
    ASSERT_TRUE(sim::declare_war_on(s, w.dr, w.mr, "AAA", "BBB").ok);
    EXPECT_TRUE(sim::at_war(s, "AAA", "BBB"));
    EXPECT_TRUE(sim::at_war(s, "CCC", "AAA")) << "the defender's ally joins";
    EXPECT_EQ(s.countries.at("AAA").stability, stability + w.dr.declaration_stability);
    EXPECT_EQ(s.opinion_events.at("BBB>AAA"), w.dr.declaration_opinion);
    EXPECT_TRUE(logged(s, "war_declared_on", "BBB"));
    EXPECT_TRUE(logged(s, "ally_joins", "CCC"));
    EXPECT_LT(sim::opinion(s, w.dr, w.graph.get(), "BBB", "AAA").total, -100);
}

TEST(Diplomacy, PeaceIsAgreedAndLeavesATruce) {
    Row w;  // AAA is the player
    sim::GameState& s = w.s();
    ASSERT_TRUE(sim::declare_war_on(s, w.dr, w.mr, "AAA", "BBB").ok);
    // BBB holds half of AAA: it is winning and refuses a white peace.
    s.campaign.provinces.at("a1").controller = "BBB";
    EXPECT_GT(sim::war_score(s, "BBB", "AAA"), w.dr.peace_accept_below_score);
    const auto refused = sim::propose_peace(s, w.dr, "AAA", "BBB");
    EXPECT_FALSE(refused.ok);
    EXPECT_NE(refused.reason.find("vantaggio"), std::string::npos) << refused.reason;
    EXPECT_TRUE(sim::at_war(s, "AAA", "BBB"));
    // Liberated: the score is even, BBB accepts.
    s.campaign.provinces.at("a1").controller.clear();
    ASSERT_TRUE(sim::propose_peace(s, w.dr, "AAA", "BBB").ok);
    EXPECT_FALSE(sim::at_war(s, "AAA", "BBB"));
    ASSERT_NE(sim::truce_between(s, "BBB", "AAA"), nullptr);
    const auto again = sim::can_declare_war(s, w.mr, "AAA", "BBB");
    EXPECT_FALSE(again.ok);
    EXPECT_NE(again.reason.find("tregua"), std::string::npos);
    // Long wars wear the winner out too: it accepts after the exhaustion months.
    ASSERT_TRUE(sim::declare_war(s, w.mr, "CCC", "BBB").ok);
    s.campaign.provinces.at("b1").controller = "CCC";
    EXPECT_FALSE(sim::accepts_peace(s, w.dr, "CCC", "BBB").ok);
    w.sim.run(w.dr.exhaustion_months * 31);
    s.campaign.provinces.at("b1").controller = "CCC";
    EXPECT_TRUE(sim::accepts_peace(s, w.dr, "CCC", "BBB").ok);
    ASSERT_NE(sim::truce_between(s, "AAA", "BBB"), nullptr) << "the truce (60 months) outlasts the exhaustion (48)";
    w.sim.run((w.dr.truce_months - w.dr.exhaustion_months) * 31);
    // The truce ends: war is possible again, and the monthly pass removed it.
    EXPECT_EQ(sim::truce_between(s, "AAA", "BBB"), nullptr);
    EXPECT_TRUE(s.truces.empty());
}

TEST(Diplomacy, WorldEvolvesWithoutThePlayerAndDeterministically) {
    std::string error;
    const auto map = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map.has_value()) << error;
    const sim::EconomyRules er = economy();
    const sim::MilitaryRules mr = military(er);
    const sim::DiplomacyRules dr = diplomacy();
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    auto game = [&] {
        geo::IssueLog log;
        auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
        sim::Setup setup;
        setup.scenario = "world_1444";
        setup.player = "VEN";
        sim::Simulation s(std::move(*c), setup);
        sim::install_core_rules(s);
        sim::schedule_documented_events(s);
        sim::install_economy(s, er, &*map);
        sim::install_economic_ai(s, er);
        sim::install_military(s, mr, graph);
        sim::install_military_ai(s, er, mr, graph);
        sim::install_diplomacy(s, dr);
        sim::install_diplomatic_ai(s, dr, mr, graph);
        s.run(365 * 2);
        return s;
    };
    const sim::Simulation a = game();
    const sim::Simulation b = game();
    EXPECT_EQ(a.checksum(), b.checksum()) << "the same campaign takes the same decisions";
    const sim::GameState& s = a.state();
    int peaces = 0, alliances = 0, declared = 0;
    for (const sim::LogEntry& e : s.log) {
        peaces += e.kind == "peace" ? 1 : 0;
        alliances += e.kind == "alliance" ? 1 : 0;
        declared += e.kind == "war_declared" ? 1 : 0;
    }
    EXPECT_GT(peaces, 0) << "wars end";
    EXPECT_GT(alliances, 0) << "alliances form";
    EXPECT_GT(declared, 0) << "new wars begin";
    // Inside the rules: the AI never acts for the player, never allies with it by itself,
    // and every truce in force keeps its two states at peace.
    for (const world::Relation& r : s.campaign.relations)
        if (r.type == "alliance" && r.status == "game") EXPECT_TRUE(r.a != "VEN" && r.b != "VEN");
    for (const sim::LogEntry& e : s.log)
        if (e.kind == "war_declared" || e.kind == "alliance" || e.kind == "gift") EXPECT_NE(e.subject, "VEN") << e.text;
    for (const sim::Truce& t : s.truces) EXPECT_FALSE(sim::at_war(s, t.a, t.b)) << t.a << " " << t.b;
}

TEST(Diplomacy, SaveKeepsTrucesOpinionsAndAlliancesAndReadsFormat4) {
    Row w;
    sim::GameState& s = w.s();
    ASSERT_TRUE(sim::send_gift(s, w.dr, "AAA", "BBB").ok);
    ASSERT_TRUE(sim::propose_alliance(s, w.dr, w.graph.get(), "AAA", "BBB").ok);
    ASSERT_TRUE(sim::declare_war_on(s, w.dr, w.mr, "CCC", "BBB").ok);
    ASSERT_TRUE(sim::propose_peace(s, w.dr, "CCC", "BBB").ok);
    w.sim.run(40);
    const auto dir = test::temp_dir("diplomacy_save");
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(w.sim, {}, dir / "d.json", error)) << error;
    std::vector<std::string> warnings;
    // The save names a scenario file; the row campaign has none, so read the state directly.
    std::ifstream in(dir / "d.json");
    const auto root = nlohmann::json::parse(in);
    EXPECT_EQ(root["meta"]["format"].get<int>(), sim::kSaveFormat);
    ASSERT_EQ(root["state"]["truces"].size(), 1u);
    EXPECT_EQ(root["state"]["truces"][0]["a"], "CCC");
    EXPECT_EQ(root["state"]["opinion_events"]["BBB>AAA"].get<int>(), s.opinion_events.at("BBB>AAA"));
    const auto rel = root["state"]["relations"];
    EXPECT_TRUE(std::any_of(rel.begin(), rel.end(), [](const auto& r) { return r["type"] == "alliance" && r["a"] == "AAA"; }));
}

TEST(Diplomacy, WorldSaveRoundTripAndFormat4Migration) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    s.state().truces.push_back({"VEN", "MIL", s.state().today + 400});
    s.state().opinion_events["MIL>VEN"] = -42;
    const auto dir = test::temp_dir("diplomacy_world_save");
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "w.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "w.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(back->checksum(), s.checksum());
    ASSERT_EQ(back->state().truces.size(), 1u);
    EXPECT_EQ(back->state().truces[0].until, s.state().today + 400);
    EXPECT_EQ(back->state().opinion_events.at("MIL>VEN"), -42);
    // A save of format 4 (before diplomacy) loads with no truce and no opinion from play.
    std::ifstream in(dir / "w.json");
    auto root = nlohmann::json::parse(in);
    in.close();
    root["meta"]["format"] = 4;
    root["state"].erase("truces");
    root["state"].erase("opinion_events");
    std::ofstream(dir / "old.json") << root.dump();
    warnings.clear();
    auto old = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(old.has_value()) << error;
    EXPECT_TRUE(old->state().truces.empty());
    EXPECT_TRUE(old->state().opinion_events.empty());
    EXPECT_FALSE(warnings.empty()) << "the conversion is said";
}

TEST(Diplomacy, PanelAndTopBarFollowTheSimulation) {
    Row w;
    sim::GameState& s = w.s();
    game::StateCard card;
    card.is_state = true;
    card.tag = "BBB";
    game::add_diplomacy_tab(card, s, w.dr, w.graph.get(), "AAA");
    const game::CardTab* d = tab(card, "Diplomazia");
    ASSERT_NE(d, nullptr);
    ASSERT_FALSE(d->sections.empty());
    EXPECT_EQ(d->sections.front().title, "Opinioni");
    EXPECT_EQ(d->sections.front().rows.front().value, "+" + std::to_string(w.dr.shared_religion + w.dr.shared_culture + w.dr.border));
    const auto ally = std::find_if(d->actions.begin(), d->actions.end(), [](const game::CardAction& a) { return a.id == "ally:BBB"; });
    ASSERT_NE(ally, d->actions.end());
    EXPECT_FALSE(ally->enabled) << "BBB's opinion is too low";
    EXPECT_FALSE(ally->reason.empty());
    // The same action through the panel's dispatcher: a gift, then the alliance.
    EXPECT_TRUE(game::run_card_action(s, w.er, "AAA", "gift:BBB", &w.mr, &w.dr, w.graph.get()).ok);
    EXPECT_TRUE(game::run_card_action(s, w.er, "AAA", "ally:BBB", &w.mr, &w.dr, w.graph.get()).ok);
    game::StateCard after;
    after.is_state = true;
    after.tag = "BBB";
    game::add_diplomacy_tab(after, s, w.dr, w.graph.get(), "AAA");
    const game::CardTab* d2 = tab(after, "Diplomazia");
    EXPECT_TRUE(std::any_of(d2->actions.begin(), d2->actions.end(), [](const game::CardAction& a) { return a.id == "unally:BBB" && a.enabled; }));
    // War through the dispatcher: the top bar's war indicator and the war tab follow.
    EXPECT_EQ(game::strategic_indicators(s, &w.er, "AAA").back().value, "0");
    EXPECT_TRUE(game::run_card_action(s, w.er, "AAA", "war:CCC", &w.mr, &w.dr, w.graph.get()).ok);
    EXPECT_EQ(game::strategic_indicators(s, &w.er, "AAA").back().value, "1");
    game::StateCard war;
    war.is_state = true;
    war.tag = "CCC";
    game::add_war_tab(war, s, w.mr, "AAA", &w.dr);
    const game::CardTab* g = tab(war, "Guerra");
    ASSERT_NE(g, nullptr);
    EXPECT_NE(g->sections.front().rows.front().note.find("punteggio"), std::string::npos);
    EXPECT_EQ(g->actions.front().id, "peace:CCC");
    EXPECT_EQ(g->actions.front().label, "Proponi pace bianca");
}

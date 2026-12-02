// Courts, successions, treaties and court events (docs/dynasties.md,
// docs/diplomacy.md, docs/scripting.md): documented rulers keep the dataset's
// name and reign, generated characters follow their state's tradition and are
// marked so, heirs are distinct people linked by ids, successions are explicit
// (heir, crisis, election) and deterministic, treaties change what the AI and
// the player may do, Lua scripts can only ask for bounded effects and never
// leave a half-applied change, and saves keep all of it (old saves get their
// courts the same way every time).

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <set>

#include <nlohmann/json.hpp>

#include "game/court_view.hpp"
#include "game/diplomacy_card.hpp"
#include "game/economy_card.hpp"
#include "sim/court_events.hpp"
#include "sim/diplomacy.hpp"
#include "sim/dynasty.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;

namespace {

sim::DynastyRules dynasty_rules() {
    geo::IssueLog log;
    auto r = sim::load_dynasty_rules(test::source_dir() / "data/rules/dynasty.json", test::source_dir() / "data/rules/names.json", log);
    EXPECT_TRUE(r.has_value()) << (log.items().empty() ? "" : log.items().front().message);
    return r ? *r : sim::DynastyRules{};
}

sim::DiplomacyRules diplomacy_rules() {
    geo::IssueLog log;
    auto r = sim::load_diplomacy_rules(test::source_dir() / "data/rules/diplomacy.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::DiplomacyRules{};
}

sim::MilitaryRules military_rules(const sim::EconomyRules& e) {
    geo::IssueLog log;
    auto r = sim::load_military_rules(test::source_dir() / "data/rules/military.json", log, &e);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::MilitaryRules{};
}

sim::EconomyRules economy_rules() {
    geo::IssueLog log;
    auto r = sim::load_economy_rules(test::source_dir() / "data/rules/economy.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::EconomyRules{};
}

sim::Simulation world_game(const std::string& player = "VEN", std::uint64_t seed = 1444) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = player;
    setup.seed = seed;
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    sim::schedule_documented_events(s);
    return s;
}

// Two monarchies and a republic in a row: AAA | BBB | CCC (republic).
world::Campaign row() {
    world::Campaign c;
    c.start_date = "1444-01-01";
    auto nation = [](const char* tag, const char* name, const char* type) {
        world::Nation n;
        n.tag = tag;
        n.name = name;
        n.entity_type = type;
        n.cultures = {"Gruppo culturale italiano (volgari italo-romanzi)"};
        n.religions = {"cattolica"};
        n.capital = std::string(tag).substr(0, 1) == "A" ? "a1" : (std::string(tag) == "BBB" ? "b1" : "c1");
        return n;
    };
    c.nations = {nation("AAA", "Alfa", "kingdom"), nation("BBB", "Beta", "duchy"), nation("CCC", "Gamma", "republic")};
    c.provinces["a1"].owner = "AAA";
    c.provinces["b1"].owner = "BBB";
    c.provinces["c1"].owner = "CCC";
    return c;
}

std::shared_ptr<sim::MovementGraph> row_graph() {
    return std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts({"a1", "b1", "c1"}, {{10, 45}, {11, 45}, {12, 45}}, {{0, 1}, {1, 2}}));
}

struct Row {
    sim::EconomyRules er = economy_rules();
    sim::MilitaryRules mr = military_rules(er);
    sim::DiplomacyRules dr = diplomacy_rules();
    std::shared_ptr<const sim::DynastyRules> dyn = std::make_shared<const sim::DynastyRules>(dynasty_rules());
    std::shared_ptr<sim::MovementGraph> graph = row_graph();
    sim::Simulation sim;
    explicit Row(const std::string& player = "AAA") : sim(row(), [&] {
        sim::Setup s;
        s.scenario = "test";
        s.player = player;
        return s;
    }()) {
        dr.dynasty = dyn;
        sim::install_economy(sim, er, nullptr);
        sim::install_military(sim, mr, graph);
        sim::install_dynasties(sim, *dyn);
        sim::install_diplomacy(sim, dr);
        for (auto& [tag, c] : sim.state().countries) c.treasury = 100 * sim::kDucat;
    }
    sim::GameState& s() { return sim.state(); }
};

bool logged(const sim::GameState& s, const std::string& kind, const std::string& subject = "") {
    return std::any_of(s.log.begin(), s.log.end(), [&](const sim::LogEntry& e) { return e.kind == kind && (subject.empty() || e.subject == subject); });
}

}  // namespace

TEST(Dynasty, EveryStateHasACourtAndOnlyDocumentedRulers) {
    const sim::DynastyRules r = dynasty_rules();
    sim::Simulation game = world_game();
    sim::install_dynasties(game, r);
    const sim::GameState& s = game.state();
    ASSERT_EQ(s.courts.size(), s.campaign.nations.size());
    int historical = 0, without = 0;
    for (const world::Nation& n : s.campaign.nations) {
        const sim::Character* ruler = sim::ruler_of(s, n.tag);
        if (n.head.empty()) {
            // No identified person (docs/rulers.md): no ruler is made up, the scenario says what governs.
            EXPECT_EQ(ruler, nullptr) << n.tag << ": a ruler invented for a state without one";
            EXPECT_FALSE(n.government_kind.empty()) << n.tag;
            EXPECT_EQ(s.courts.at(n.tag).heir, 0u) << n.tag;
            ++without;
            continue;
        }
        ASSERT_NE(ruler, nullptr) << n.tag;
        EXPECT_EQ(ruler->nation, n.tag);
        // The documented ruler is the dataset's, with the dataset's identity.
        EXPECT_TRUE(ruler->historical);
        EXPECT_EQ(ruler->name, n.head.name);
        EXPECT_EQ(ruler->person, n.head.wikidata);
        EXPECT_EQ(ruler->birth_date, n.head.birth);
        // The game's own birth day is the documented one when the day is known, an estimate otherwise.
        EXPECT_EQ(ruler->birth_estimated, n.head.birth.size() != 10) << n.tag;
        if (n.head.birth.size() == 10) EXPECT_EQ(sim::format_iso(sim::from_serial(ruler->birth)), n.head.birth) << n.tag;
        EXPECT_GE(sim::age_of(s, *ruler), 0) << n.tag;
        EXPECT_EQ(ruler->traits.size(), 2u);
        // Republics and other elective states have no heir and no hereditary law.
        const sim::Court& court = s.courts.at(n.tag);
        if (r.elective(n)) {
            EXPECT_EQ(court.law, "elective");
            EXPECT_EQ(court.heir, 0u);
        }
        ++historical;
    }
    EXPECT_EQ(historical, 170) << "the rulers identified for 1444 (data/history/1444/reports/rulers.md)";
    EXPECT_EQ(historical + without, static_cast<int>(s.campaign.nations.size()));
    // France: Carlo VII, documented, reigning since 1422, born on 22 February 1403.
    const sim::Character* charles = sim::ruler_of(s, "FRA");
    ASSERT_NE(charles, nullptr);
    EXPECT_EQ(charles->name, "Carlo VII di Francia");
    EXPECT_TRUE(charles->historical);
    EXPECT_EQ(charles->birth_date, "1403-02-22");
    // Florence: a republic; Cosimo de' Medici leads it in fact, without a sovereign title.
    const sim::Character* cosimo = sim::ruler_of(s, "FIR");
    ASSERT_NE(cosimo, nullptr);
    EXPECT_EQ(cosimo->name, "Cosimo de' Medici");
    EXPECT_EQ(s.courts.at("FIR").title.find("re "), std::string::npos);
    EXPECT_NE(s.courts.at("FIR").title.find("di fatto"), std::string::npos);
    EXPECT_TRUE(s.campaign.nation("FIR")->head.de_facto);
    // Lucca: governed by its councils, no one at its head.
    EXPECT_EQ(sim::ruler_of(s, "LUC"), nullptr);
    EXPECT_EQ(s.campaign.nation("LUC")->government_kind, "collective");
}

TEST(Dynasty, HeirsAreDistinctPeopleWithPlausibleAgesAndLinks) {
    const sim::DynastyRules r = dynasty_rules();
    sim::Simulation game = world_game();
    sim::install_dynasties(game, r);
    const sim::GameState& s = game.state();
    int heirs = 0;
    for (const auto& [tag, court] : s.courts) {
        if (court.heir == 0) continue;
        ++heirs;
        const sim::Character& ruler = s.characters.at(court.ruler);
        const sim::Character& heir = s.characters.at(court.heir);
        EXPECT_NE(heir.id, ruler.id);
        EXPECT_EQ(heir.dynasty, ruler.dynasty);
        EXPECT_FALSE(heir.historical) << "the dataset documents no heir";
        const std::string rel = sim::relation_to_ruler(s, heir);
        if (heir.father == ruler.id) {
            EXPECT_TRUE(rel == "figlio" || rel == "figlia");
            EXPECT_GE(sim::age_of(s, ruler) - sim::age_of(s, heir), r.parent_gap_min - 1) << tag;
        } else {
            EXPECT_TRUE(rel == "fratello" || rel == "parente") << rel;
            EXPECT_GE(sim::age_of(s, heir), 13);
        }
        if (court.law == "agnatic") EXPECT_EQ(heir.sex, 'm') << tag;
        const auto line = sim::succession_line(s, r, tag);
        ASSERT_FALSE(line.empty());
        EXPECT_EQ(line.front(), heir.id) << "the designated heir is first in the line";
    }
    EXPECT_GT(heirs, 100);
}

TEST(Dynasty, SameCampaignSameCourts) {
    const sim::DynastyRules r = dynasty_rules();
    sim::Simulation a = world_game(), b = world_game();
    sim::install_dynasties(a, r);
    sim::install_dynasties(b, r);
    EXPECT_EQ(a.checksum(), b.checksum());
    sim::Simulation c = world_game("VEN", 99);
    sim::install_dynasties(c, r);
    EXPECT_NE(a.checksum(), c.checksum()) << "another seed, other generated characters";
}

TEST(Dynasty, SuccessionCrownsTheHeirOrSaysWhyNot) {
    Row w;
    sim::GameState& s = w.s();
    const sim::DynastyRules& r = *w.dyn;
    sim::Court& court = s.courts.at("AAA");
    ASSERT_NE(court.heir, 0u);
    const std::uint64_t heir = court.heir, old = court.ruler;
    const std::uint64_t now = sim::succeed(s, r, "AAA", "prova");
    EXPECT_EQ(now, heir);
    EXPECT_EQ(s.courts.at("AAA").ruler, heir);
    EXPECT_FALSE(s.characters.at(old).alive());
    EXPECT_EQ(s.courts.at("AAA").reign_start, s.today);
    EXPECT_TRUE(logged(s, "succession", "AAA"));
    EXPECT_EQ(s.campaign.nation("AAA")->head.name, s.characters.at(heir).name) << "the head shown follows the court";
    // No valid heir: a crisis brings a relative, said in the journal.
    sim::Court& b = s.courts.at("BBB");
    if (b.heir) s.characters.at(b.heir).death = s.today;
    b.heir = 0;
    const std::uint64_t chosen = sim::succeed(s, r, "BBB", "prova");
    EXPECT_TRUE(logged(s, "succession_crisis", "BBB"));
    EXPECT_NE(s.characters.at(chosen).note.find("crisi"), std::string::npos);
    // A republic elects.
    sim::succeed(s, r, "CCC", "prova");
    EXPECT_TRUE(logged(s, "election", "CCC"));
    EXPECT_EQ(s.courts.at("CCC").heir, 0u);
}

TEST(Dynasty, DocumentedEndOfReignBecomesASuccession) {
    Row w;
    sim::GameState& s = w.s();
    const std::uint64_t ruler = s.courts.at("AAA").ruler, heir = s.courts.at("AAA").heir;
    w.sim.schedule(sim::EventSpec{s.today + 10, "reign_end", "AAA", "fine del regno di prova", "", 0, "reign_end:AAA"});
    w.sim.run(11);
    EXPECT_FALSE(s.characters.at(ruler).alive());
    EXPECT_EQ(s.courts.at("AAA").ruler, heir);
    EXPECT_TRUE(logged(s, "reign_end", "AAA"));
}

TEST(Dynasty, CourtViewNamesWithoutFaces) {
    Row w;
    const game::CourtView v = game::court_view(w.s(), *w.dyn, "AAA");
    ASSERT_TRUE(v.ruler.has_value());
    EXPECT_EQ(v.ruler->origin, "personaggio generato, non storico");
    EXPECT_TRUE(v.ruler->identity.generated);
    EXPECT_EQ(v.ruler->identity.full_name, v.ruler->name);
    ASSERT_TRUE(v.heir.has_value());
    EXPECT_FALSE(v.line.empty());
    game::StateCard card;
    card.is_state = true;
    card.tag = "AAA";
    game::add_court_tab(card, v);
    ASSERT_EQ(card.tabs.size(), 1u);
    EXPECT_EQ(card.tabs.front().title, "Corte");
    // No row of the court speaks of a portrait any more.
    for (const game::CardSection& sec : card.tabs.front().sections)
        for (const game::CardRow& row : sec.rows) {
            EXPECT_NE(row.label, "Ritratto");
            EXPECT_EQ(row.value.find("ritratto"), std::string::npos) << row.value;
        }
}

TEST(Dynasty, TraitsPushTheChoicesModerately) {
    Row w;
    sim::GameState& s = w.s();
    s.characters.at(s.courts.at("BBB").ruler).traits = {"diplomatico"};
    const sim::TraitEffects fx = sim::ruler_effects(s, *w.dyn, "BBB");
    EXPECT_LT(fx.alliance_opinion, 0) << "a diplomatic ruler accepts with less";
    // BBB thinks of AAA: same religion and culture, a border (15 + 10 - 10 = 15).
    sim::change_opinion(s, w.dr, "BBB", "AAA", 3);  // 18: under 30, over 30 - 15
    EXPECT_TRUE(sim::can_propose_alliance(s, w.dr, w.graph.get(), "AAA", "BBB").ok);
    s.characters.at(s.courts.at("BBB").ruler).traits = {"aggressivo"};
    EXPECT_FALSE(sim::can_propose_alliance(s, w.dr, w.graph.get(), "AAA", "BBB").ok);
}

TEST(Diplomacy2, PactsForbidWarAndExpire) {
    Row w("");
    sim::GameState& s = w.s();
    sim::change_opinion(s, w.dr, "BBB", "AAA", 40);
    ASSERT_TRUE(sim::propose_pact(s, w.dr, w.graph.get(), "AAA", "BBB", 60).ok);
    const auto war = sim::can_declare_war(s, w.mr, "AAA", "BBB");
    EXPECT_FALSE(war.ok);
    EXPECT_NE(war.reason.find("patto"), std::string::npos);
    EXPECT_FALSE(sim::propose_pact(s, w.dr, w.graph.get(), "AAA", "BBB", 60).ok) << "one pact at a time";
    // Breaking it costs stability and the other's goodwill, and opens the way to war.
    const std::int64_t stability = s.countries.at("AAA").stability;
    ASSERT_TRUE(sim::break_pact(s, w.dr, "AAA", "BBB").ok);
    EXPECT_LT(s.countries.at("AAA").stability, stability);
    EXPECT_TRUE(sim::can_declare_war(s, w.mr, "AAA", "BBB").ok);
    // A pact ends at its term: the monthly pass removes it.
    sim::change_opinion(s, w.dr, "CCC", "BBB", 40);
    ASSERT_TRUE(sim::propose_pact(s, w.dr, w.graph.get(), "BBB", "CCC", 60).ok);
    w.sim.run(61 * 31);
    EXPECT_EQ(sim::treaty_between(s, "non_aggression", "BBB", "CCC"), nullptr);
}

TEST(Diplomacy2, MarriagesNeedTwoMonarchiesAndEndWithWar) {
    Row w("");
    sim::GameState& s = w.s();
    sim::change_opinion(s, w.dr, "BBB", "AAA", 60);
    sim::change_opinion(s, w.dr, "CCC", "BBB", 60);
    EXPECT_FALSE(sim::can_propose_marriage(s, w.dr, w.graph.get(), "BBB", "CCC").ok) << "CCC is a republic";
    ASSERT_TRUE(sim::propose_marriage(s, w.dr, w.graph.get(), "AAA", "BBB").ok);
    EXPECT_NE(sim::treaty_between(s, "royal_marriage", "AAA", "BBB"), nullptr);
    ASSERT_TRUE(sim::declare_war_on(s, w.dr, w.mr, "AAA", "BBB").ok);
    EXPECT_EQ(sim::treaty_between(s, "royal_marriage", "AAA", "BBB"), nullptr);
    EXPECT_TRUE(logged(s, "marriage_ended"));
    // Denouncing: both think worse of the other.
    ASSERT_TRUE(sim::denounce(s, w.dr, "BBB", "CCC").ok);
    EXPECT_LT(s.opinion_events.at("BBB>CCC"), 0);
    EXPECT_FALSE(sim::pair_history(s, "BBB", "CCC").empty());
}

TEST(Diplomacy2, ProposalsToThePlayerAreAnsweredOnce) {
    Row w("AAA");
    sim::GameState& s = w.s();
    s.proposals.push_back({s.next_proposal_id++, "alliance", "BBB", "AAA", s.today, s.today + 30});
    const std::uint64_t id = s.proposals.back().id;
    // Through the panel's dispatcher, as the player.
    EXPECT_TRUE(game::run_card_action(s, w.er, "AAA", "accept:" + std::to_string(id), &w.mr, &w.dr, w.graph.get()).ok);
    EXPECT_TRUE(sim::allied(s, "AAA", "BBB"));
    EXPECT_FALSE(game::run_card_action(s, w.er, "AAA", "accept:" + std::to_string(id), &w.mr, &w.dr, w.graph.get()).ok) << "already decided";
    // A refusal costs the proposer's goodwill; an unanswered one expires.
    s.proposals.push_back({s.next_proposal_id++, "non_aggression", "CCC", "AAA", s.today, s.today + 30});
    ASSERT_TRUE(game::run_card_action(s, w.er, "AAA", "decline:" + std::to_string(s.proposals.back().id), &w.mr, &w.dr, w.graph.get()).ok);
    EXPECT_EQ(s.opinion_events.at("CCC>AAA"), w.dr.decline_opinion);
    s.proposals.push_back({s.next_proposal_id++, "royal_marriage", "BBB", "AAA", s.today, s.today + 5});
    w.sim.run(40);
    EXPECT_TRUE(s.proposals.empty());
    EXPECT_TRUE(logged(s, "proposal_expired", "AAA"));
    // The panel offers the answers for a pending proposal.
    s.proposals.push_back({s.next_proposal_id++, "peace", "BBB", "AAA", s.today, s.today + 30});
    game::StateCard card;
    card.is_state = true;
    card.tag = "BBB";
    game::add_diplomacy_tab(card, s, w.dr, w.graph.get(), "AAA");
    const auto& actions = card.tabs.front().actions;
    EXPECT_TRUE(std::any_of(actions.begin(), actions.end(), [](const game::CardAction& a) { return a.id.rfind("accept:", 0) == 0; }));
    EXPECT_TRUE(std::any_of(actions.begin(), actions.end(), [](const game::CardAction& a) { return a.id.rfind("pact:BBB:", 0) == 0; }) ||
                std::any_of(actions.begin(), actions.end(), [](const game::CardAction& a) { return a.id == "unpact:BBB"; }));
}

TEST(CourtEvents, ScriptRunsWithBoundedEffectsAndNoPartialChanges) {
    Row w;
    sim::GameState& s = w.s();
    std::string error;
    auto ok = sim::CourtEvents::from_source(R"(
events = {
  { id = "dono", once = true,
    condition = function(ctx) return ctx.tag == "AAA" end,
    effect = function(ctx) ctx:add_stability(5); ctx:change_opinion("BBB", 99); ctx:log("un fatto di corte") end },
  { id = "rotto",
    condition = function(ctx) return ctx.tag == "BBB" end,
    effect = function(ctx) ctx:add_stability(0.5); error("a metà") end },
}
)", "test.lua", error);
    ASSERT_TRUE(ok.has_value()) << error;
    const std::int64_t a = s.countries.at("AAA").stability, b = s.countries.at("BBB").stability;
    auto report = ok->run(s, &w.dr, w.dyn.get());
    EXPECT_EQ(s.countries.at("AAA").stability, a + 500) << "at most half a point";
    EXPECT_EQ(s.opinion_events.at("BBB>AAA"), 20) << "at most 20 points";
    EXPECT_TRUE(logged(s, "court_event", "AAA"));
    EXPECT_EQ(s.countries.at("BBB").stability, b) << "an effect that fails changes nothing";
    ASSERT_EQ(report.errors.size(), 1u);
    EXPECT_NE(report.errors.front().find("rotto"), std::string::npos);
    report = ok->run(s, &w.dr, w.dyn.get());
    EXPECT_EQ(s.countries.at("AAA").stability, a + 500) << "once: not again";
}

TEST(CourtEvents, BrokenOrHostileScriptsAreRefusedOrStopped) {
    Row w;
    std::string error;
    EXPECT_FALSE(sim::CourtEvents::from_source("events = { {", "bad.lua", error).has_value());
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(sim::CourtEvents::from_source("x = 1", "none.lua", error).has_value());
    EXPECT_NE(error.find("events"), std::string::npos);
    // No files, no system, no unseeded random numbers.
    auto sandbox = sim::CourtEvents::from_source(R"(
events = { { id = "s", condition = function(ctx) return io == nil and os == nil and load == nil and math.random == nil end,
             effect = function(ctx) ctx:log("sandbox ok") end } }
)", "s.lua", error);
    ASSERT_TRUE(sandbox.has_value()) << error;
    sandbox->run(w.s(), &w.dr, w.dyn.get());
    EXPECT_TRUE(logged(w.s(), "court_event")) << "the condition saw an empty sandbox";
    // A loop that never ends is stopped and reported, the game goes on.
    auto loop = sim::CourtEvents::from_source(R"(events = { { id = "loop", condition = function(ctx) while true do end end, effect = function(ctx) end } })",
                                              "loop.lua", error);
    ASSERT_TRUE(loop.has_value()) << error;
    const auto report = loop->run(w.s(), &w.dr, w.dyn.get());
    EXPECT_FALSE(report.errors.empty());
    // The limit is per call: conditions well under it never trip it, however many calls
    // came before (each about 60,000 instructions, the limit is 200,000).
    auto busy = sim::CourtEvents::from_source(R"(events = { { id = "busy", condition = function(ctx) local x = 0 for i = 1, 30000 do x = x + i end return false end,
                                                         effect = function(ctx) end } })",
                                              "busy.lua", error);
    ASSERT_TRUE(busy.has_value()) << error;
    for (int pass = 0; pass < 6; ++pass) {
        const auto r = busy->run(w.s(), &w.dr, w.dyn.get());
        EXPECT_GT(r.checked, 0);
        EXPECT_TRUE(r.errors.empty()) << "pass " << pass << ": " << (r.errors.empty() ? "" : r.errors.front());
    }
    // A context kept after the call cannot be used again.
    auto keep = sim::CourtEvents::from_source(R"(
saved = nil
events = { { id = "keep", condition = function(ctx) if saved then saved:add_stability(0.5) end saved = ctx return false end, effect = function(ctx) end } }
)", "keep.lua", error);
    ASSERT_TRUE(keep.has_value()) << error;
    const std::int64_t before = w.s().countries.at("AAA").stability;
    const auto r2 = keep->run(w.s(), &w.dr, w.dyn.get());
    EXPECT_FALSE(r2.errors.empty()) << "the old context refuses";
    EXPECT_EQ(w.s().countries.at("AAA").stability, before);
    // The game's own script loads.
    auto court = sim::CourtEvents::load(test::source_dir() / "data/scripts/court.lua", error);
    ASSERT_TRUE(court.has_value()) << error;
    EXPECT_GE(court->event_ids().size(), 4u);
}

TEST(Dynasty, SavesKeepCourtsAndOldSavesGetTheSameCourtsEachTime) {
    const sim::DynastyRules r = dynasty_rules();
    sim::Simulation game = world_game();
    sim::install_dynasties(game, r);
    sim::GameState& s = game.state();
    sim::succeed(s, r, "FRA", "prova");
    s.treaties.push_back({s.next_treaty_id++, "non_aggression", "VEN", "MIL", s.today, s.today + 900});
    s.proposals.push_back({s.next_proposal_id++, "alliance", "MIL", "VEN", s.today, s.today + 30});
    s.diplomatic_history.push_back({s.today, "pact", "VEN", "MIL", "patto"});
    const auto dir = test::temp_dir("dynasty_save");
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(game, {}, dir / "d.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "d.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(back->checksum(), game.checksum());
    EXPECT_EQ(back->state().courts.at("FRA").ruler, s.courts.at("FRA").ruler);
    EXPECT_EQ(back->state().characters.size(), s.characters.size());
    EXPECT_EQ(back->state().treaties.size(), 1u);
    EXPECT_EQ(back->state().proposals.size(), 1u);
    // Loading does not make new characters: installing on a loaded save keeps its courts.
    const std::size_t people = back->state().characters.size();
    sim::install_dynasties(*back, r);
    EXPECT_EQ(back->state().characters.size(), people);
    // A save of format 5 (before the courts): its courts are built the same way each time.
    std::ifstream in(dir / "d.json");
    auto root = nlohmann::json::parse(in);
    in.close();
    root["meta"]["format"] = 5;
    for (const char* k : {"courts", "characters", "dynasties", "treaties", "proposals", "diplomatic_history", "next_character_id", "next_treaty_id", "next_proposal_id"})
        root["state"].erase(k);
    std::ofstream(dir / "old.json") << root.dump();
    auto o1 = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    auto o2 = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(o1.has_value() && o2.has_value()) << error;
    EXPECT_TRUE(o1->state().courts.empty());
    sim::install_dynasties(*o1, r);
    sim::install_dynasties(*o2, r);
    EXPECT_EQ(o1->state().courts.size(), o1->state().campaign.nations.size());
    EXPECT_EQ(o1->checksum(), o2->checksum());
}

TEST(Dynasty, WorldWithCourtsStaysDeterministicAndTheAiLeavesThePlayerToDecide) {
    std::string error;
    const auto map = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map.has_value()) << error;
    const sim::EconomyRules er = economy_rules();
    const sim::MilitaryRules mr = military_rules(er);
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    auto run = [&] {
        sim::Simulation s = world_game("VEN");
        sim::DiplomacyRules dr = diplomacy_rules();
        dr.dynasty = std::make_shared<const sim::DynastyRules>(dynasty_rules());
        sim::install_economy(s, er, &*map);
        sim::install_military(s, mr, graph);
        sim::install_dynasties(s, *dr.dynasty);
        sim::install_diplomacy(s, dr);
        sim::install_diplomatic_ai(s, dr, mr, graph);
        auto events = sim::CourtEvents::load(test::source_dir() / "data/scripts/court.lua", error);
        EXPECT_TRUE(events.has_value()) << error;
        sim::install_court_events(s, std::make_shared<sim::CourtEvents>(std::move(*events)), std::make_shared<const sim::DiplomacyRules>(dr), dr.dynasty);
        s.run(365 * 2);
        return s;
    };
    const sim::Simulation a = run(), b = run();
    EXPECT_EQ(a.checksum(), b.checksum());
    const sim::GameState& s = a.state();
    int successions = 0;
    for (const sim::LogEntry& e : s.log) successions += e.kind == "succession" ? 1 : 0;
    EXPECT_GT(successions, 0) << "rulers die and heirs reign";
    // Treaties with the player only by its answer; the AI may have asked.
    for (const sim::Treaty& t : s.treaties) EXPECT_TRUE(t.a != "VEN" && t.b != "VEN") << t.type;
    for (const sim::Proposal& p : s.proposals) EXPECT_EQ(p.to, "VEN");
}

// The strategic interface (docs/interface.md): the top bar shows only what the
// simulation has, the national panel's relations and province tab come from
// the campaign, the minimap maps the camera's view (also across the date line),
// the panel slides without depending on the campaign's time, and the fixed
// parts of the screen never cover one another at the usual resolutions.

#include <gtest/gtest.h>

#include <algorithm>

#include "game/hud.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

sim::EconomyRules economy() {
    geo::IssueLog log;
    auto r = sim::load_economy_rules(test::source_dir() / "data/rules/economy.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::EconomyRules{};
}

sim::Simulation world_game(const std::string& player, const sim::EconomyRules& r) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = player;
    sim::Simulation s(std::move(*c), setup);
    sim::install_economy(s, r, nullptr);
    return s;
}

const game::Indicator* find(const std::vector<game::Indicator>& v, game::IndicatorIcon icon) {
    for (const game::Indicator& i : v)
        if (i.icon == icon) return &i;
    return nullptr;
}

const game::CardRow* row(const game::CardTab& tab, const std::string& label) {
    for (const game::CardSection& s : tab.sections)
        for (const game::CardRow& r : s.rows)
            if (r.label == label) return &r;
    return nullptr;
}

}  // namespace

TEST(Hud, IndicatorsAreTheSimulationsOwnNumbers) {
    const sim::EconomyRules r = economy();
    sim::Simulation game = world_game("VEN", r);
    sim::GameState& s = game.state();
    auto ind = game::strategic_indicators(s, &r, "VEN");
    const game::Indicator* treasury = find(ind, game::IndicatorIcon::Treasury);
    ASSERT_NE(treasury, nullptr);
    EXPECT_EQ(treasury->value, sim::format_money(s.countries.at("VEN").treasury));
    const sim::Money balance = sim::forecast(s, r, "VEN").balance();
    EXPECT_EQ(treasury->delta, (balance >= 0 ? "+" : "") + sim::format_money(balance));
    ASSERT_NE(find(ind, game::IndicatorIcon::Stability), nullptr);
    EXPECT_EQ(find(ind, game::IndicatorIcon::Debt), nullptr) << "no loans: no debt indicator";
    EXPECT_EQ(find(ind, game::IndicatorIcon::Provinces)->value, std::to_string(sim::provinces_held(s, "VEN")));
    EXPECT_EQ(find(ind, game::IndicatorIcon::Army)->value, "0");
    EXPECT_EQ(find(ind, game::IndicatorIcon::Wars)->value, "0");
    // Prestige, manpower, population do not exist in the simulation: no indicator for them.
    EXPECT_EQ(ind.size(), 5u);

    // A war and an occupied province show up, with who it is about.
    s.campaign.relations.push_back(world::Relation{"war", "VEN", "MIL", "1444-01-01", "", "", ""});
    const std::string padova = "padova";
    ASSERT_EQ(s.campaign.provinces.at(padova).owner, "VEN");
    s.campaign.provinces.at(padova).controller = "MIL";
    s.countries.at("VEN").loans.push_back(50'000);
    ind = game::strategic_indicators(s, &r, "VEN");
    EXPECT_EQ(find(ind, game::IndicatorIcon::Wars)->value, "1");
    EXPECT_NE(find(ind, game::IndicatorIcon::Wars)->tooltip.find("Ducato di Milano"), std::string::npos);
    EXPECT_EQ(find(ind, game::IndicatorIcon::Provinces)->delta, "-1");
    ASSERT_NE(find(ind, game::IndicatorIcon::Debt), nullptr);
    // Without the economy only the facts of the campaign remain; an unknown state has none.
    EXPECT_EQ(find(game::strategic_indicators(s, nullptr, "VEN"), game::IndicatorIcon::Treasury), nullptr);
    EXPECT_TRUE(game::strategic_indicators(s, &r, "XYZ").empty());
    EXPECT_TRUE(game::strategic_indicators(s, &r, "").empty());
}

TEST(Hud, RelationMarksComeFromTheCampaign) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    const world::Relation* war = nullptr;
    const world::Relation* bond = nullptr;
    for (const world::Relation& r : c->relations) {
        if (!war && r.type == "war" && c->nation(r.a) && c->nation(r.b)) war = &r;
        if (!bond && r.type == "vassal" && c->nation(r.a) && c->nation(r.b)) bond = &r;
    }
    ASSERT_NE(war, nullptr);
    ASSERT_NE(bond, nullptr);
    const auto marks = game::relation_marks(*c, war->a);
    const auto it = std::find_if(marks.begin(), marks.end(), [&](const game::RelationMark& m) { return m.tag == war->b; });
    ASSERT_NE(it, marks.end());
    EXPECT_EQ(it->side, game::RelationSide::Hostile);
    const auto subject = game::relation_marks(*c, bond->a);
    const auto lord = std::find_if(subject.begin(), subject.end(), [&](const game::RelationMark& m) { return m.tag == bond->b; });
    ASSERT_NE(lord, subject.end());
    EXPECT_EQ(lord->side, game::RelationSide::Bond);
    // Each other state at most once per side; never the state itself.
    for (const auto& m : marks) {
        EXPECT_NE(m.tag, war->a);
        EXPECT_EQ(std::count_if(marks.begin(), marks.end(), [&](const game::RelationMark& o) { return o.tag == m.tag && o.side == m.side; }), 1);
    }
    // A state with no relation in the data has no marks (nothing invented).
    world::Campaign empty = *c;
    empty.relations.clear();
    EXPECT_TRUE(game::relation_marks(empty, war->a).empty());
}

TEST(Hud, ProvinceTabKeepsOwnerAndControllerApart) {
    std::string error;
    const auto map = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map.has_value()) << error;
    const sim::EconomyRules r = economy();
    geo::IssueLog log;
    auto mr = sim::load_military_rules(test::source_dir() / "data/rules/military.json", log, &r);
    ASSERT_TRUE(mr.has_value());
    sim::Simulation game = world_game("VEN", r);
    sim::GameState& s = game.state();
    const world::ProvinceRecord* cremona = map->province("cremona");
    ASSERT_NE(cremona, nullptr);
    const auto index = static_cast<std::uint32_t>(cremona - map->provinces.data());
    auto tab_of = [&] {
        game::StateCard card;
        game::add_province_tab(card, s.campaign, *map, index, &s, &*mr);
        EXPECT_EQ(card.tabs.size(), 1u);
        return card.tabs.front();
    };
    // An enemy army in the province is not an occupation.
    sim::Army a;
    a.id = 7;
    a.owner = "VEN";
    a.province = "cremona";
    sim::Regiment reg;
    reg.id = 1;
    reg.type = "infantry";
    reg.men = reg.max_men = 1000;
    a.regiments.push_back(reg);
    s.armies[7] = a;
    game::CardTab t = tab_of();
    EXPECT_EQ(row(t, "Titolare")->value, "Ducato di Milano");
    EXPECT_EQ(row(t, "Controllo")->value, "il titolare");
    ASSERT_NE(row(t, "Esercito 7"), nullptr);
    EXPECT_EQ(row(t, "Esercito 7")->value, "Repubblica di Venezia");
    // Occupation in progress: said as such, the controller is still the owner.
    s.occupations["cremona"] = sim::Occupation{"VEN", 12};
    t = tab_of();
    ASSERT_NE(row(t, "Occupazione in corso"), nullptr);
    EXPECT_NE(row(t, "Occupazione in corso")->note.find("12 giorni su 30"), std::string::npos);
    EXPECT_EQ(row(t, "Controllo")->value, "il titolare");
    // Occupied: the controller changes, the owner does not.
    s.occupations.erase("cremona");
    s.campaign.provinces.at("cremona").controller = "VEN";
    t = tab_of();
    EXPECT_EQ(row(t, "Titolare")->value, "Ducato di Milano");
    EXPECT_EQ(row(t, "Controllo")->value, "Repubblica di Venezia");
    // A capital with an enemy army: a siege would be needed, and it is not simulated.
    const world::Nation* milan = s.campaign.nation("MIL");
    ASSERT_NE(milan, nullptr);
    const world::ProvinceRecord* capital = map->province(milan->capital);
    ASSERT_NE(capital, nullptr);
    s.armies[7].province = milan->capital;
    game::StateCard card;
    game::add_province_tab(card, s.campaign, *map, static_cast<std::uint32_t>(capital - map->provinces.data()), &s, &*mr);
    ASSERT_NE(row(card.tabs.front(), "Assedio"), nullptr);
    EXPECT_EQ(row(card.tabs.front(), "Assedio")->value, "non simulato");
    ASSERT_NE(row(card.tabs.front(), "Capitale"), nullptr);
}

TEST(Hud, TabsFollowTheReadingOrder) {
    game::StateCard card;
    for (const char* t : {"Storia", "Simbolo", "Governo", "Guerra", "Economia", "Altro", "Provincia", "Diplomazia", "Società"})
        card.tabs.push_back(game::CardTab{t, {}, {}});
    game::order_tabs(card);
    std::vector<std::string> titles;
    for (const auto& t : card.tabs) titles.push_back(t.title);
    EXPECT_EQ(titles, (std::vector<std::string>{"Provincia", "Governo", "Società", "Economia", "Guerra", "Diplomazia", "Storia", "Simbolo", "Altro"}));
}

TEST(Hud, MinimapMapsTheViewAcrossTheDateLine) {
    const game::MinimapGeometry g{{100, 50, 460, 230}, 360, -90, 90};
    const geo::Vec2 centre = g.to_box({0, 0});
    EXPECT_FLOAT_EQ(static_cast<float>(centre.x), 280);
    EXPECT_FLOAT_EQ(static_cast<float>(centre.y), 140);
    const geo::Vec2 back = g.to_world(static_cast<float>(centre.x), static_cast<float>(centre.y));
    EXPECT_NEAR(back.x, 0, 1e-6);
    EXPECT_NEAR(back.y, 0, 1e-6);
    // A view in the middle: one rectangle.
    auto v = g.view(-10, 30, 35, 60);
    ASSERT_EQ(v.size(), 1u);
    EXPECT_FLOAT_EQ(v[0].x0, 270);
    EXPECT_FLOAT_EQ(v[0].x1, 310);
    EXPECT_FLOAT_EQ(v[0].y0, 80);
    EXPECT_FLOAT_EQ(v[0].y1, 105);
    // Across the date line: two rectangles, one on each edge.
    v = g.view(170, 200, -10, 10);
    ASSERT_EQ(v.size(), 2u);
    EXPECT_FLOAT_EQ(v[0].x1, 460);
    EXPECT_FLOAT_EQ(v[1].x0, 100);
    EXPECT_FLOAT_EQ(v[1].x1, 120);
    // A camera already past the date line (left beyond +180) wraps the same way.
    EXPECT_EQ(g.view(530, 560, -10, 10).size(), 2u);
    // Wider than the world: the whole width.
    v = g.view(-300, 300, -20, 20);
    ASSERT_EQ(v.size(), 1u);
    EXPECT_FLOAT_EQ(v[0].x0, 100);
    EXPECT_FLOAT_EQ(v[0].x1, 460);
}

TEST(Hud, PanelSlidesInRealTimeAndCanSkipTheAnimation) {
    game::PanelSlide p;
    EXPECT_FALSE(p.visible());
    p.advance(0.09, true, true);
    EXPECT_NEAR(p.t, 0.5f, 1e-4);
    EXPECT_GT(p.eased(), p.t) << "ease-out: fast at first";
    p.advance(1.0, true, true);
    EXPECT_FLOAT_EQ(p.t, 1.0f);
    p.advance(0.05, false, true);
    EXPECT_TRUE(p.visible()) << "still sliding out";
    p.advance(1.0, false, true);
    EXPECT_FALSE(p.visible());
    p.advance(0.0, true, false);
    EXPECT_FLOAT_EQ(p.t, 1.0f) << "without animation it jumps";
}

TEST(Hud, FixedPartsNeverOverlapAtTheUsualResolutions) {
    struct Size {
        float w, h, ps;
    };
    for (const Size z : {Size{1280, 720, 1}, Size{1366, 768, 1}, Size{1600, 900, 1}, Size{1920, 1080, 1}, Size{2560, 1440, 1}, Size{3200, 1800, 2}}) {
        SCOPED_TRACE(std::to_string(static_cast<int>(z.w)) + "x" + std::to_string(static_cast<int>(z.h)));
        const game::HudLayout l = game::layout_hud(z.w, z.h, z.ps, 6, 6, 2.0);
        const std::vector<game::ScreenBox> parts = {l.top_bar, l.rail_box, l.minimap_frame, l.panel};
        for (std::size_t i = 0; i < parts.size(); ++i) {
            EXPECT_GE(parts[i].x0, 0);
            EXPECT_GE(parts[i].y0, 0);
            EXPECT_LE(parts[i].x1, z.w);
            EXPECT_LE(parts[i].y1, z.h);
            for (std::size_t k = i + 1; k < parts.size(); ++k)
                if (!(i == 2 && k == 3)) EXPECT_FALSE(game::overlaps(parts[i], parts[k])) << i << " and " << k;
        }
        EXPECT_FALSE(game::overlaps(l.minimap_frame, l.panel)) << "the panel leaves the minimap visible";
        EXPECT_EQ(l.rail.size(), 6u) << "every button of the left bar fits";
        EXPECT_GE(l.panel.x1 - l.panel.x0, 400 * z.ps);
        EXPECT_LT(l.panel.x1 - l.panel.x0, z.w * 0.45f) << "the map stays the larger part";
        for (const game::ScreenBox& c : l.minimap_controls) {
            EXPECT_GE(c.x0, l.minimap_frame.x0);
            EXPECT_LE(c.x1, l.minimap_frame.x1);
            EXPECT_LE(c.y1, l.minimap_frame.y1);
        }
        EXPECT_GE(l.left_column, l.rail_box.x1);
    }
}

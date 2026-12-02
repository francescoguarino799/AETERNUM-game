// E4.4: what a campaign costs, winter quarters, preparation, the seasons of the AI
// (docs/military.md, "Campagne: costi, quartieri e preparazione"). The numbered tests follow the
// list of the brief. Synthetic provinces, except those named Real*.

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <memory>

#include "movement_test_world.hpp"
#include "sim/ai.hpp"
#include "sim/army_campaign.hpp"
#include "sim/date.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/save.hpp"
#include "sim/simulation.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

namespace {

using sim::CampaignCosts;
using sim::CampaignNeeds;
using sim::CampaignPreparation;
using sim::CampaignRules;
using sim::SeasonChoice;
using sim::SeasonOutlook;
using sim::ThermalDay;

const sim::MilitaryRules& military() {
    static const sim::MilitaryRules r = real_rules();
    return r;
}
const CampaignRules& rules() { return military().campaign; }
const sim::CampaignPrices kPrices{40000, 30000, 800000};

// A month in a place: low and high in degrees, mean, snow and drought in thousandths.
ThermalDay day_of_climate(int low_c, int high_c, int snow = 0, int drought = 0) {
    ThermalDay t;
    t.low = low_c * 10;
    t.high = high_c * 10;
    t.mean = (low_c + high_c) * 5;
    t.snow = snow;
    t.drought = drought;
    return t;
}
const ThermalDay kTemperateSummer = day_of_climate(14, 26);
const ThermalDay kHardWinter = day_of_climate(-22, -12, 1000);
const ThermalDay kAridSummer = day_of_climate(26, 42, 0, 900);
const ThermalDay kMildWinter = day_of_climate(6, 14, 0, 100);

CampaignCosts costs_at(const ThermalDay& t, int men = 10000, std::int64_t fodder = 0, int harshness = 1000, bool quarters = false, int lodged = 1000) {
    return sim::campaign_costs(rules(), sim::campaign_needs(rules(), military().exposure, t, harshness, men, fodder, quarters, lodged), kPrices);
}

world::Campaign one_state(const std::vector<std::string>& provinces, const std::string& owner = "AAA") {
    world::Campaign c;
    c.id = "test";
    c.name = "test";
    world::Nation n;
    n.tag = "AAA";
    n.name = "Aaa";
    n.capital = provinces.front();
    c.nations.push_back(n);
    for (const std::string& id : provinces) {
        world::ProvinceState p;
        p.owner = owner;
        c.provinces.emplace(id, p);
    }
    return c;
}

sim::EconomyRules economy_rules() {
    aeternum::geo::IssueLog log;
    return *sim::load_economy_rules(kRoot / "data/rules/economy.json", log);
}

struct Field {
    std::unique_ptr<sim::Simulation> s;
    std::uint64_t id = 0;
    sim::MilitaryRules rules;
    [[nodiscard]] const sim::Army& army() const { return s->state().armies.at(id); }
};

// An army standing in the first province, with or without an economy to pay for it.
Field field(const World& w, const sim::Date& date, const std::string& owner = "AAA", const std::vector<std::string>& types = {"infantry", "infantry"}, bool with_economy = false, std::int64_t development = 10) {
    Field f;
    f.rules = real_rules();
    sim::Setup setup;
    setup.scenario = "test";
    setup.seed = 3;
    setup.start = date;
    f.s = std::make_unique<sim::Simulation>(one_state({"a", "b"}, owner), setup);
    if (with_economy) sim::install_economy(*f.s, economy_rules(), nullptr);
    sim::install_military(*f.s, f.rules, w.graph);
    sim::GameState& s = f.s->state();
    for (const char* id : {"a", "b"}) s.provinces[id].development = static_cast<int>(development);
    f.id = sim::place_army_for_tests(s, f.rules, "AAA", "a", types);
    return f;
}

World of_months(const std::array<world::MonthClimate, 12>& months) { return make_world({{"a", 0, months}, {"b", 1, months}}, {{0, 1}}); }
const auto kArctic = year_of(-38, 5, 20);

}  // namespace

// 1. A temperate summer asks for nothing beyond pay and rations.
TEST(ArmyCampaign, ATemperateSummerCostsNothingExtra) {
    const CampaignCosts c = costs_at(kTemperateSummer, 10000, 10000);
    EXPECT_EQ(c.total(), 0);
    EXPECT_EQ(sim::pasture_permille(rules(), kTemperateSummer), 1000);
}

// 2. A hard winter: fuel, clothing, fodder, all of them.
TEST(ArmyCampaign, AHardWinterAsksForFuelClothingAndFodder) {
    const CampaignCosts c = costs_at(kHardWinter, 10000, 10000);
    EXPECT_GT(c.fuel, 0);
    EXPECT_GT(c.clothing, 0);
    EXPECT_GT(c.fodder, 0);
    EXPECT_EQ(c.water, 0);
    EXPECT_EQ(sim::pasture_permille(rules(), kHardWinter), 0);
    // A real weight against pay (0.5 d.c. a regiment: 5 for 10000 men of infantry), not a ruin.
    EXPECT_GT(c.total(), 500);
    EXPECT_LT(c.total(), 10000);
}

// 3. No universal discount for summer: heat and drought have their own bill.
TEST(ArmyCampaign, AnAridSummerHasItsOwnCosts) {
    const CampaignCosts c = costs_at(kAridSummer, 10000, 10000);
    EXPECT_GT(c.water, 0);
    EXPECT_GT(c.fodder, 0) << "the pasture is burnt";
    EXPECT_EQ(c.fuel, 0);
    EXPECT_GT(c.total(), costs_at(kTemperateSummer, 10000, 10000).total());
}

// 4 and 7. It is the conditions, not the calendar: two Januaries, two bills.
TEST(ArmyCampaign, TheSameMonthCostsDifferentlyByPlace) {
    const CampaignCosts north = costs_at(kHardWinter, 10000, 10000), south = costs_at(kMildWinter, 10000, 10000);
    EXPECT_EQ(south.fuel, 0);
    EXPECT_EQ(south.clothing, 0);
    EXPECT_GT(north.total(), 5 * std::max<std::int64_t>(1, south.total()));
    // And in the simulation, on the same day: two provinces, the same army.
    const World w = make_world({{"a", 0, kArctic}, {"b", 1, kMild}}, {{0, 1}});
    Field f = field(w, {1444, 1, 15});
    const auto cold = sim::army_campaign_view(f.s->state(), nullptr, f.rules, *w.graph, f.army());
    f.s->state().armies.at(f.id).province = "b";
    const auto mild = sim::army_campaign_view(f.s->state(), nullptr, f.rules, *w.graph, f.army());
    EXPECT_GT(cold.monthly.total(), mild.monthly.total());
}

// 5. A larger army costs more, in proportion.
TEST(ArmyCampaign, ALargeArmyCostsMoreThanASmallOne) {
    const std::int64_t small = costs_at(kHardWinter, 5000).total(), large = costs_at(kHardWinter, 50000).total();
    EXPECT_NEAR(static_cast<double>(large) / static_cast<double>(small), 10.0, 0.1);
}

// 6. Cavalry eats fodder; the rate is by unit, in the rules, not by its name in the code.
TEST(ArmyCampaign, CavalryNeedsFodderInfantryDoesNot) {
    const World w = of_months(kArctic);
    Field foot = field(w, {1444, 1, 15}, "AAA", {"infantry", "infantry"});
    Field horse = field(w, {1444, 1, 15}, "AAA", {"cavalry", "cavalry"});
    const auto a = sim::army_campaign_view(foot.s->state(), nullptr, foot.rules, *w.graph, foot.army());
    const auto b = sim::army_campaign_view(horse.s->state(), nullptr, horse.rules, *w.graph, horse.army());
    EXPECT_EQ(a.monthly.fodder, 0);
    EXPECT_GT(b.monthly.fodder, 0);
    EXPECT_EQ(a.monthly.fuel, b.monthly.fuel) << "the same men, the same fire";
    EXPECT_EQ(rules().fodder_per_1000.count("artillery"), 0u) << "no data on its train: nothing invented";
}

// 8 and 22. Each component once; pay is not touched; a month's bill reaches the accounts once.
TEST(ArmyCampaign, CostsAreCountedOnce) {
    const World w = of_months(kArctic);
    Field f = field(w, {1444, 1, 1}, "AAA", {"infantry", "infantry"}, true);
    sim::GameState& s = f.s->state();
    s.countries["AAA"].treasury = 100000000;
    const auto pay = sim::military_upkeep(s, economy_rules(), "AAA");
    f.s->advance(31);  // to the close of January
    ASSERT_TRUE(s.campaign_due.count("AAA"));
    const CampaignCosts due = s.campaign_due.at("AAA");
    EXPECT_GT(due.fuel, 0);
    EXPECT_EQ(due.total(), due.fodder + due.fuel + due.clothing + due.water + due.logistics + due.lodging + due.preparation);
    f.s->advance(29);  // to the close of February: January's bill is paid
    const sim::Ledger l = s.countries.at("AAA").last_month;
    EXPECT_EQ(l.campaign, due.total());
    EXPECT_EQ(l.military, pay) << "pay is what it was";
    EXPECT_EQ(s.campaign_paid.at("AAA").total(), due.total());
    EXPECT_EQ(l.expenses(), l.court + l.administration + l.interest + l.military + l.reinforcement + l.collection + l.upkeep + l.campaign);
}

TEST(ArmyCampaign, WoodAndClothComeOutOfTheStock) {
    const World w = of_months(kArctic);
    Field f = field(w, {1444, 1, 1}, "AAA", {"infantry", "infantry"}, true);
    sim::GameState& s = f.s->state();
    s.countries["AAA"].treasury = 100000000;
    auto& wood = s.province_goods["a"].goods["wood"];
    wood.stock = 1000000;
    auto& cloth = s.province_goods["a"].goods["cloth"];
    cloth.stock = 1000000;
    f.s->advance(31);
    EXPECT_LT(wood.stock, 1000000);
    EXPECT_EQ(wood.foraged, 1000000 - wood.stock) << "an outflow of its own";
    EXPECT_LT(cloth.stock, 1000000);
    EXPECT_EQ(f.army().campaign.provided, 1000);
}

// 15 and a shortage: what is not there is not bought, and the exposure runs faster.
TEST(ArmyCampaign, NoStockNoFire) {
    const World w = of_months(kArctic);
    Field f = field(w, {1444, 1, 1}, "AAA", {"infantry", "infantry"}, true);
    sim::GameState& s = f.s->state();
    s.countries["AAA"].treasury = 100000000;
    s.province_goods["a"].goods["wood"].stock = 0;
    s.province_goods["a"].goods["cloth"].stock = 0;
    f.s->advance(31);
    EXPECT_EQ(f.army().campaign.provided, 0);
    EXPECT_EQ(s.campaign_due.count("AAA") ? s.campaign_due.at("AAA").fuel : 0, 0) << "nothing bought, nothing to pay";
    const sim::CampaignOffsets o = sim::campaign_offsets(rules(), f.army().campaign, false, 1000, military().exposure);
    EXPECT_EQ(o.vulnerability, rules().unprovided_vulnerability);
    // A state with an empty treasury buys nothing either, and creates no money.
    Field g = field(w, {1444, 1, 1}, "AAA", {"infantry", "infantry"}, true);
    g.s->state().countries["AAA"].treasury = -100000000;  // well below what a month's income brings in before the bill
    g.s->advance(31);
    EXPECT_EQ(g.army().campaign.provided, 0);
}

// 9 and 10. In and out; the order and the share of the leg survive.
TEST(ArmyCampaign, EnteringAndLeavingQuartersKeepsTheOrder) {
    const World w = make_world({{"a", 0, kMild}, {"b", 20, kMild}}, {{0, 1}});
    Field f = field(w, {1444, 1, 1});
    sim::GameState& s = f.s->state();
    ASSERT_TRUE(sim::order_move(s, f.rules, *w.graph, f.id, "b", false).ok);
    f.s->advance(5);
    const std::int64_t progress = f.army().order.leg_progress;
    ASSERT_GT(progress, 0);
    ASSERT_TRUE(sim::enter_quarters(s, f.rules, *w.graph, f.id, false).ok);
    EXPECT_TRUE(f.army().campaign.quarters);
    EXPECT_FALSE(sim::enter_quarters(s, f.rules, *w.graph, f.id, false).ok) << "already there";
    f.s->advance(20);
    EXPECT_EQ(f.army().order.leg_progress, progress) << "the march waits";
    EXPECT_EQ(f.army().order.destination, "b");
    EXPECT_EQ(sim::days_to_arrival(s, f.rules, *w.graph, f.army()), -1);
    ASSERT_TRUE(sim::leave_quarters(s, f.id, false).ok);
    f.s->advance(1);
    EXPECT_GT(f.army().order.leg_progress, progress) << "it goes on from where it was";
    EXPECT_FALSE(sim::leave_quarters(s, f.id, false).ok);
}

TEST(ArmyCampaign, ANewOrderLeavesTheQuarters) {
    const World w = of_months(kMild);
    Field f = field(w, {1444, 1, 1});
    sim::GameState& s = f.s->state();
    ASSERT_TRUE(sim::enter_quarters(s, f.rules, *w.graph, f.id, false).ok);
    ASSERT_TRUE(sim::order_move(s, f.rules, *w.graph, f.id, "b", false).ok);
    EXPECT_FALSE(f.army().campaign.quarters);
}

TEST(ArmyCampaign, QuartersAreOnlyInFriendlyLandsAndEndWithAnEnemy) {
    const World w = of_months(kMild);
    Field abroad = field(w, {1444, 1, 1}, "");
    EXPECT_FALSE(sim::can_enter_quarters(abroad.s->state(), abroad.rules, *w.graph, abroad.id).ok);
    Field home = field(w, {1444, 1, 1});
    ASSERT_TRUE(sim::enter_quarters(home.s->state(), home.rules, *w.graph, home.id, false).ok);
    home.s->state().armies.at(home.id).retreating = true;
    home.s->advance(1);
    EXPECT_FALSE(home.army().campaign.quarters);
}

// Quarters are not free, and a small province does not hold a large army.
TEST(ArmyCampaign, QuartersCostAndCapacityMatters) {
    const CampaignCosts open = costs_at(kHardWinter, 10000, 10000, 1500);
    const CampaignCosts roof = costs_at(kHardWinter, 10000, 10000, 1500, true, 1000);
    EXPECT_GT(roof.lodging, 0);
    EXPECT_LT(roof.fuel, open.fuel);
    EXPECT_LT(roof.fodder, open.fodder);
    EXPECT_LT(roof.logistics, open.logistics);
    const CampaignCosts crowded = costs_at(kHardWinter, 10000, 10000, 1500, true, 300);
    EXPECT_GT(crowded.lodging, roof.lodging) << "overcrowded";
    EXPECT_GT(crowded.fuel, roof.fuel) << "the savings go with the room";
    const std::int64_t worst = costs_at(kHardWinter, 10000, 10000, 1500, true, 200).lodging;
    EXPECT_GE(worst, crowded.lodging);
    EXPECT_EQ(costs_at(kHardWinter, 10000, 10000, 1500, true, 15).lodging, worst) << "bounded: a tiny province does not ruin a state";
    EXPECT_EQ(costs_at(kHardWinter, 10000, 10000, 1500, true, 0).lodging, worst) << "and with no break at no room at all";
    EXPECT_EQ(sim::lodging_permille(rules(), 3000, 10), 1000);
    EXPECT_EQ(sim::lodging_permille(rules(), 12000, 10), 250);
    // In mild conditions quarters are a pure cost: no reason to use them for nothing.
    EXPECT_GT(costs_at(kTemperateSummer, 10000, 0, 1000, true).total(), costs_at(kTemperateSummer).total());
}

// 11.
TEST(ArmyCampaign, FatigueRecoversBetterInQuarters) {
    const World w = of_months(kMild);
    Field camp = field(w, {1444, 6, 1});
    Field roof = field(w, {1444, 6, 1});
    for (Field* f : {&camp, &roof}) {  // in open country: a city gives this by itself (E4.5)
        f->s->state().provinces["b"].development = 6;
        f->s->state().armies.at(f->id).province = "b";
    }
    camp.s->state().armies.at(camp.id).fatigue.level = 70000;
    roof.s->state().armies.at(roof.id).fatigue.level = 70000;
    ASSERT_TRUE(sim::enter_quarters(roof.s->state(), roof.rules, *w.graph, roof.id, false).ok);
    camp.s->advance(6);
    roof.s->advance(6);
    EXPECT_LT(roof.army().fatigue.level, camp.army().fatigue.level);
    EXPECT_GT(roof.army().fatigue.level, 0) << "no recovery at once";
}

// 12. Quarters lessen the exposure, and never remove the worst.
TEST(ArmyCampaign, QuartersLessenTheExposureNotTheWorst) {
    const World w = of_months(kArctic);
    Field camp = field(w, {1444, 12, 1});
    Field roof = field(w, {1444, 12, 1});
    for (Field* f : {&camp, &roof}) {  // in open country: a city gives this by itself (E4.5)
        f->s->state().provinces["b"].development = 6;
        f->s->state().armies.at(f->id).province = "b";
    }
    ASSERT_TRUE(sim::enter_quarters(roof.s->state(), roof.rules, *w.graph, roof.id, false).ok);
    camp.s->advance(45);
    roof.s->advance(45);
    EXPECT_LT(roof.army().exposure.cold, camp.army().exposure.cold);
    sim::ArmyCampaign all;
    all.quarters = true;
    all.prepared_cold = 1000;
    const sim::CampaignOffsets o = sim::campaign_offsets(rules(), all, true, 1000, military().exposure);
    EXPECT_LE(o.cold + military().exposure.shelter_cold, rules().max_offset);
    EXPECT_GT(sim::cold_severity(military().exposure, -400) - o.cold - military().exposure.shelter_cold, 0) << "the worst cold always bites";
}

// 13 and 14. Preparation costs, and without the money it does not happen.
TEST(ArmyCampaign, PreparationCostsAndHelps) {
    const World w = of_months(kArctic);
    Field f = field(w, {1444, 11, 1}, "AAA", {"infantry", "infantry"}, true);
    sim::GameState& s = f.s->state();
    s.countries["AAA"].treasury = 100000000;
    s.province_goods["a"].goods["cloth"].stock = 10000000;
    s.province_goods["a"].goods["wood"].stock = 10000000;
    const auto stock = s.province_goods["a"].goods["cloth"].stock;
    ASSERT_TRUE(sim::prepare_campaign(s, f.rules, *w.graph, f.id, CampaignPreparation::Cold, false).ok);
    EXPECT_EQ(f.army().campaign.prepared_cold, 1000);
    EXPECT_LT(s.province_goods["a"].goods["cloth"].stock, stock) << "real cloth";
    EXPECT_GT(s.campaign_due.at("AAA").preparation, 0) << "on the bill";
    const sim::CampaignOffsets o = sim::campaign_offsets(rules(), f.army().campaign, false, 1000, military().exposure);
    EXPECT_EQ(o.cold, rules().prepare_cold_offset);
    // It fades.
    f.s->advance(31);
    EXPECT_EQ(f.army().campaign.prepared_cold, 1000 - rules().prepare_fade_monthly);
    // Not on the march, not abroad, not with an empty treasury.
    Field poor = field(w, {1444, 11, 1}, "AAA", {"infantry", "infantry"}, true);
    poor.s->state().countries["AAA"].treasury = 0;
    const sim::ActionResult no_money = sim::can_prepare(poor.s->state(), poor.rules, *w.graph, poor.id, CampaignPreparation::Cold);
    EXPECT_FALSE(no_money.ok);
    Field abroad = field(w, {1444, 11, 1}, "", {"infantry"}, true);
    EXPECT_FALSE(sim::can_prepare(abroad.s->state(), abroad.rules, *w.graph, abroad.id, CampaignPreparation::Cold).ok);
}

TEST(ArmyCampaign, ThereIsAPreparationAgainstHeat) {
    const World w = of_months(kMild);
    Field f = field(w, {1444, 5, 1}, "AAA", {"infantry"}, true);
    sim::GameState& s = f.s->state();
    s.countries["AAA"].treasury = 100000000;
    ASSERT_TRUE(sim::prepare_campaign(s, f.rules, *w.graph, f.id, CampaignPreparation::Heat, false).ok);
    EXPECT_EQ(f.army().campaign.prepared_heat, 1000);
    EXPECT_EQ(sim::campaign_offsets(rules(), f.army().campaign, false, 1000, military().exposure).heat, rules().prepare_heat_offset);
}

// 15. Provisions carried cover what the land does not give, and then they are gone.
TEST(ArmyCampaign, ProvisionsCoverAShortage) {
    const World w = of_months(kMild);
    Field none = field(w, {1444, 5, 1}, "");
    Field fed = field(w, {1444, 5, 1}, "");
    fed.s->state().armies.at(fed.id).campaign.provisions = 40000;  // two months for 2000 men
    none.s->advance(31);
    fed.s->advance(31);
    EXPECT_LT(none.army().supply_permille, 1000) << "lands of no state: no supply lines";
    EXPECT_EQ(fed.army().supply_permille, 1000);
    EXPECT_LT(fed.army().campaign.provisions, 40000);
    const auto hunger = [](const Field& f) {
        const auto it = f.s->state().losses_by_cause.find("AAA");
        return it == f.s->state().losses_by_cause.end() ? std::int64_t{0} : it->second.supply;
    };
    EXPECT_GT(hunger(none), hunger(fed)) << "hunger stays its own cause";
}

// 16. A real siege of a capital, E4.5 not begun: with the same conditions it goes as it did without the costs of
// a campaign, to the last thousandth; in the cold the besiegers pay what any army there pays, and it goes on.
namespace {
struct Besieged {
    int progress = 0, garrison_losses = 0;
    bool under_siege = false;
    std::int64_t fuel_asked = 0;
    bool could_quarter = true;
};
Besieged besiege(const World& w, const sim::Date& start, bool costs) {
    world::Campaign c = one_state({"a", "c"});
    world::Nation other;
    other.tag = "BBB";
    other.name = "Bbb";
    other.capital = "c";
    c.nations.push_back(other);
    c.provinces["c"].owner = "BBB";
    sim::MilitaryRules m = real_rules();
    m.campaign.enabled = costs;
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = start;
    sim::Simulation s(std::move(c), setup);
    sim::install_military(s, m, w.graph);
    s.state().provinces["a"].development = 10;
    s.state().provinces["c"].development = 3;
    const std::uint64_t id = sim::place_army_for_tests(s.state(), m, "AAA", "c", std::vector<std::string>(8, "infantry"));
    EXPECT_TRUE(sim::declare_war(s.state(), m, "AAA", "BBB", false).ok);
    s.advance(25);
    Besieged out;
    out.could_quarter = sim::can_enter_quarters(s.state(), m, *w.graph, id).ok;
    out.fuel_asked = s.state().armies.at(id).campaign.wood;
    const auto o = s.state().occupations.find("c");
    if (o != s.state().occupations.end()) {
        out.under_siege = o->second.fortified;
        out.progress = o->second.progress;
        out.garrison_losses = o->second.garrison_losses;
    }
    return out;
}
}  // namespace

TEST(ArmyCampaign, ASiegeIsNotChangedByTheCostsOfACampaign) {
    const World mild = make_world({{"a", 0, kMild}, {"c", 1, kMild}}, {{0, 1}});
    const Besieged with = besiege(mild, {1444, 6, 2}, true), without = besiege(mild, {1444, 6, 2}, false);
    ASSERT_TRUE(with.under_siege);
    EXPECT_GT(with.progress, 0);
    EXPECT_EQ(with.progress, without.progress);
    EXPECT_EQ(with.garrison_losses, without.garrison_losses);
    const World arctic = make_world({{"a", 0, kArctic}, {"c", 1, kArctic}}, {{0, 1}});
    const Besieged cold = besiege(arctic, {1444, 12, 2}, true);
    EXPECT_TRUE(cold.under_siege);
    EXPECT_GT(cold.fuel_asked, 0) << "the besiegers burn wood like any army";
    EXPECT_FALSE(cold.could_quarter) << "no quarters under the walls of the enemy";
}

// --- the choices of the AI ---------------------------------------------------------------

namespace {
std::shared_ptr<sim::MovementGraph> real_graph_for_outlook() {
    static std::shared_ptr<sim::MovementGraph> graph;
    static bool tried = false;
    if (tried) return graph;
    tried = true;
    std::string error;
    const auto map = world::read_world_map(kRoot / "data/geo/build/world.aegeo", error);
    if (!map) return nullptr;
    auto g = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    aeternum::geo::IssueLog log;
    sim::attach_movement_environment(*g, kRoot, real_rules().movement_environment, log);
    if (g->time_model()) graph = g;
    return graph;
}
}  // namespace

namespace {
SeasonOutlook outlook(std::int64_t loss_ppm, std::int64_t treasury, int development = 10) {
    SeasonOutlook o;
    o.men = 10000;
    o.days_to_target = 20;
    o.expected_loss_ppm = o.expected_loss_prepared_ppm = loss_ppm;
    o.extra_costs_monthly = 2000;
    o.treasury = treasury;
    o.income_monthly = 10000;
    o.target_development = development;
    return o;
}
}  // namespace

// 18.
TEST(ArmyCampaign, TheAiGoesOnWhenItIsWorthIt) {
    EXPECT_EQ(sim::weigh_season(rules(), outlook(0, 100000)).choice, SeasonChoice::Continue);
    EXPECT_EQ(sim::season_choice_name(SeasonChoice::Continue), std::string("continue"));
}

// 17 and the rest of the choices.
TEST(ArmyCampaign, TheAiStopsInTheWrongSeason) {
    SeasonOutlook o = outlook(400000, 100000);  // four men in ten
    o.in_danger_here = true;
    o.can_quarter = true;
    EXPECT_EQ(sim::weigh_season(rules(), o).choice, SeasonChoice::WinterQuarters);
    o.can_quarter = false;
    o.can_withdraw = true;
    EXPECT_EQ(sim::weigh_season(rules(), o).choice, SeasonChoice::Withdraw);
    o.can_withdraw = false;
    EXPECT_EQ(sim::weigh_season(rules(), o).choice, SeasonChoice::Halt);
    // Not in danger where it stands: it simply does not go.
    o.in_danger_here = false;
    o.can_quarter = true;
    EXPECT_EQ(sim::weigh_season(rules(), o).choice, SeasonChoice::Halt);
}

// 19. No money for it: not sustained, whatever it would win. Unless it defends.
TEST(ArmyCampaign, TheAiAvoidsWhatItCannotPayFor) {
    SeasonOutlook poor = outlook(0, 1000);
    const auto w = sim::weigh_season(rules(), poor);
    EXPECT_FALSE(w.affordable);
    EXPECT_NE(w.choice, SeasonChoice::Continue);
    poor.defending = true;
    EXPECT_EQ(sim::weigh_season(rules(), poor).choice, SeasonChoice::Continue) << "at home it pays what it must";
}

// A rich state carries a campaign a poor one cannot; nothing depends on where it is.
TEST(ArmyCampaign, WealthNotGeographyDecides) {
    SeasonOutlook base = outlook(20000, 6000);
    base.in_danger_here = true;
    SeasonOutlook rich = base;
    rich.treasury = 120000;
    const auto a = sim::weigh_season(rules(), base), b = sim::weigh_season(rules(), rich);
    EXPECT_GT(b.benefit, a.benefit);
    // A case between the two.
    SeasonOutlook between = outlook(0, 6000);
    between.extra_costs_monthly = 800;
    between.days_to_target = 40;
    between.expected_loss_ppm = 50000;  // 7,7 of cost: above 5,25 of benefit for the poor, below 10 for the rich
    between.target_development = 10;
    SeasonOutlook wealthy = between;
    wealthy.treasury = 240000;
    EXPECT_EQ(sim::weigh_season(rules(), between).choice == SeasonChoice::Halt, true);
    EXPECT_NE(sim::weigh_season(rules(), wealthy).choice, SeasonChoice::Halt);
}

TEST(ArmyCampaign, ThePreparationCanTurnTheScales) {
    SeasonOutlook o = outlook(400000, 100000);
    o.expected_loss_prepared_ppm = 10000;
    o.prepare_cost = 1000;
    o.in_danger_here = true;
    o.can_quarter = true;
    EXPECT_EQ(sim::weigh_season(rules(), o).choice, SeasonChoice::Prepare);
    o.treasury = 1500;  // not with what it has
    EXPECT_NE(sim::weigh_season(rules(), o).choice, SeasonChoice::Prepare);
}

// Worth going, and a preparation that spares more than it costs: first that. If it spares less, it goes as it is.
TEST(ArmyCampaign, TheAiPreparesWhenItPaysEvenIfTheCampaignIsWorthIt) {
    SeasonOutlook o = outlook(0, 100000);
    o.expected_loss_ppm = 30000;  // 3 of the 8,3 of cost
    o.expected_loss_prepared_ppm = 10000;  // 1: it spares 2
    o.prepare_cost = 1000;
    EXPECT_EQ(sim::weigh_season(rules(), o).choice, SeasonChoice::Prepare);
    o.prepare_cost = 3000;
    EXPECT_NE(sim::weigh_season(rules(), o).choice, SeasonChoice::Prepare);
}

// Against what it would meet: a campaign in the heat buys no winter clothes.
TEST(ArmyCampaign, RealThePreparationMatchesTheClimateOfTheTarget) {
    const auto graph = real_graph_for_outlook();
    if (!graph) GTEST_SKIP() << "environment not imported";
    aeternum::geo::IssueLog log;
    auto campaign = world::load_campaign(kRoot / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(campaign.has_value());
    const sim::MilitaryRules m = real_rules();
    const sim::EconomyRules e = economy_rules();
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.start = sim::Date{1444, 6, 1};
    sim::Simulation s(std::move(*campaign), setup);
    sim::install_economy(s, e, nullptr);
    sim::install_military(s, m, graph);
    sim::Army a;
    a.owner = "VEN";
    a.province = s.state().campaign.nation("VEN")->capital;
    a.km_per_day = 20;
    const sim::SeasonOutlook hot = sim::season_outlook(s.state(), e, m, *graph, a, "irq_al_basrah", 30);
    EXPECT_TRUE(hot.prepare_against_heat);
    const sim::SeasonOutlook cold = sim::season_outlook(s.state(), e, m, *graph, a, "rus_sakha_yakutia", 190);
    EXPECT_FALSE(cold.prepare_against_heat);
}

TEST(ArmyCampaign, CloseToTheLimitTheAiSlowsDown) {
    SeasonOutlook o = outlook(0, 100000);
    o.expected_loss_ppm = 30000;  // 8,3 of cost against 9,2 of benefit
    const auto w = sim::weigh_season(rules(), o);
    EXPECT_EQ(w.choice, SeasonChoice::SlowDown) << w.cost << " of " << w.benefit;
}

// In a whole simulation: an AI army in its own arctic lands goes into quarters by itself, with no war.
TEST(ArmyCampaign, TheAiChoosesQuartersInASimulation) {
    const World w = of_months(kArctic);
    sim::MilitaryRules m = real_rules();
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = sim::Date{1444, 11, 20};
    sim::Simulation s(one_state({"a", "b"}), setup);
    const sim::EconomyRules e = economy_rules();
    sim::install_economy(s, e, nullptr);
    sim::install_military(s, m, w.graph);
    sim::install_military_ai(s, e, m, w.graph);
    s.state().countries["AAA"].treasury = 100000000;
    s.state().provinces["a"].development = 30;
    s.state().provinces["b"].development = 30;
    s.state().provinces["b"].development = 6;  // no town: under a city's roof quarters would add nothing (E4.5)
    const std::uint64_t id = sim::place_army_for_tests(s.state(), m, "AAA", "b", {"infantry", "infantry"});
    s.advance(45);
    ASSERT_TRUE(s.state().armies.count(id));
    EXPECT_TRUE(s.state().armies.at(id).campaign.quarters);
    EXPECT_GT(s.state().ai_diagnostics["season:peace_quarters"], 0);
    // Out again in the short arctic summer, and not before: it looks two months ahead.
    bool left = false;
    int left_on_month = 0;
    for (int d = 0; d < 300 && !left; ++d) {
        s.advance(1);
        left = !s.state().armies.at(id).campaign.quarters;
        left_on_month = sim::from_serial(s.state().today).month;
    }
    EXPECT_TRUE(left);
    EXPECT_GE(left_on_month, 4);
    EXPECT_LE(left_on_month, 9);
    EXPECT_GT(s.state().ai_diagnostics["season:peace_left_quarters"], 0);
}

// A season's bill is no reason to give up an army: only a deficit without it, or a treasury that cannot carry it.
TEST(ArmyCampaign, AWinterBillIsNotADeficit) {
    EXPECT_FALSE(sim::deficit_calls_for_cuts(rules(), 100, 0, 0, 0));
    EXPECT_TRUE(sim::deficit_calls_for_cuts(rules(), -100, 0, 0, 1000000)) << "a real deficit";
    EXPECT_FALSE(sim::deficit_calls_for_cuts(rules(), -100, 500, 0, 1000000));
    EXPECT_TRUE(sim::deficit_calls_for_cuts(rules(), -100, 500, 0, 100));
}

// E4.4.1: the plan of a month's reinforcements neither: the accounts drop it by themselves if it cannot be paid.
TEST(ArmyCampaign, AMonthsReinforcementsAreNotADeficit) {
    EXPECT_FALSE(sim::deficit_calls_for_cuts(rules(), -100, 0, 500, 0)) << "at the end of a war, even with nothing in the treasury";
    EXPECT_TRUE(sim::deficit_calls_for_cuts(rules(), -600, 0, 500, 1000000)) << "what is left is a deficit";
    EXPECT_FALSE(sim::deficit_calls_for_cuts(rules(), -600, 200, 500, 1000000)) << "and what is left of that, the season's bill";
}

namespace {
// AAA's army in lands of no state, on the way to BBB, at war, the first of the month about to come.
// (In enemy lands it would be holding an occupation, which the season does not weigh; in a third state's it
// would be on its forced return home: both come first and are unchanged.)
struct AtWar {
    std::unique_ptr<sim::Simulation> s;
    std::uint64_t id = 0;
    sim::MilitaryRules m = real_rules();
    sim::EconomyRules e = economy_rules();
};
AtWar on_the_way_to_war(const World& w) {
    AtWar out;
    world::Campaign c = one_state({"a", "n", "b", "c"});
    world::Nation other;
    other.tag = "BBB";
    other.name = "Bbb";
    other.capital = "c";
    c.nations.push_back(other);
    c.provinces["n"].owner.clear();
    c.provinces["b"].owner = "BBB";
    c.provinces["c"].owner = "BBB";
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = sim::Date{1444, 11, 30};
    out.s = std::make_unique<sim::Simulation>(std::move(c), setup);
    sim::install_economy(*out.s, out.e, nullptr);
    sim::install_military(*out.s, out.m, w.graph);
    sim::install_military_ai(*out.s, out.e, out.m, w.graph);
    sim::GameState& s = out.s->state();
    s.countries["AAA"].treasury = 100000000;
    s.provinces["a"].development = 10;
    s.provinces["b"].development = 1;  // not worth much
    s.provinces["c"].development = 10;
    s.provinces["n"].development = 10;
    out.id = sim::place_army_for_tests(s, out.m, "AAA", "n", {"infantry", "infantry"});
    EXPECT_TRUE(sim::declare_war(s, out.m, "AAA", "BBB", false).ok);
    return out;
}
}  // namespace

// 17 in a whole simulation: the wrong season, in lands with no supply lines. It does not stop there to starve.
TEST(ArmyCampaign, AStrandedArmyFallsBackInTheWrongSeason) {
    const World w = make_world({{"a", 0, kArctic}, {"n", 1, kArctic}, {"b", 2, kArctic}, {"c", 3, kArctic}}, {{0, 1}, {1, 2}, {2, 3}});
    AtWar f = on_the_way_to_war(w);
    f.s->advance(2);
    sim::GameState& s = f.s->state();
    EXPECT_GT(s.ai_diagnostics["season:withdraw"], 0);
    EXPECT_EQ(s.armies.at(f.id).order.destination, "a");
}

// 18 in a whole simulation: the same war in a mild climate goes on.
TEST(ArmyCampaign, TheSameCampaignInAMildSeasonGoesOn) {
    const World w = make_world({{"a", 0, kMild}, {"n", 1, kMild}, {"b", 2, kMild}, {"c", 3, kMild}}, {{0, 1}, {1, 2}, {2, 3}});
    AtWar f = on_the_way_to_war(w);
    f.s->advance(2);
    sim::GameState& s = f.s->state();
    EXPECT_EQ(s.ai_diagnostics["season:withdraw"], 0);
    EXPECT_GT(s.ai_diagnostics["season:continue"], 0);
    EXPECT_EQ(s.armies.at(f.id).order.destination, "b");
}

// --- E4.4.1 ---------------------------------------------------------------------------------

namespace {
sim::SeasonPlanInput winter_ahead() {
    sim::SeasonPlanInput in;
    in.men = 10000;
    in.months_to_danger = 2;
    in.loss_none = 200000;
    in.loss_prepared = 100000;
    in.loss_quarters = 50000;
    in.loss_both = 20000;
    in.cost_prepare = 1000;
    in.cost_quarters = 2000;
    in.can_prepare = true;
    in.can_quarter = true;
    in.treasury = 1000000;
    in.expenses_monthly = 5000;
    in.balance = 1000;
    return in;
}
}  // namespace

// Two months ahead it prepares; quarters only as the season arrives.
TEST(ArmyCampaign, ThePlanPreparesAheadAndQuartersLater) {
    sim::SeasonPlanInput in = winter_ahead();
    sim::SeasonPlan plan = sim::decide_season_plan(rules(), in);
    EXPECT_TRUE(plan.prepare);
    EXPECT_FALSE(plan.quarters);
    in.months_to_danger = 1;
    plan = sim::decide_season_plan(rules(), in);
    EXPECT_TRUE(plan.quarters);
    EXPECT_TRUE(plan.prepare) << "both are worth it";
    in.months_to_danger = 3;
    plan = sim::decide_season_plan(rules(), in);
    EXPECT_FALSE(plan.prepare) << "too soon: it would fade before it was needed";
    EXPECT_FALSE(plan.quarters);
}

TEST(ArmyCampaign, ThePlanDoesNothingWithNothingAhead) {
    sim::SeasonPlanInput in = winter_ahead();
    in.loss_none = 0;
    const sim::SeasonPlan plan = sim::decide_season_plan(rules(), in);
    EXPECT_FALSE(plan.prepare);
    EXPECT_FALSE(plan.quarters);
    EXPECT_EQ(plan.months_to_danger, -1);
}

// A poor state accepts the risk: no ruin for a preparation.
TEST(ArmyCampaign, APoorStateGivesUpAPreparation) {
    sim::SeasonPlanInput in = winter_ahead();
    in.treasury = 5000;  // the cost is a fifth of it
    sim::SeasonPlan plan = sim::decide_season_plan(rules(), in);
    EXPECT_FALSE(plan.prepare);
    EXPECT_STREQ(plan.refused, "budget");
    in = winter_ahead();
    in.loans = 1;
    EXPECT_FALSE(sim::decide_season_plan(rules(), in).prepare) << "not on credit";
    in = winter_ahead();
    in.balance = -1;
    EXPECT_FALSE(sim::decide_season_plan(rules(), in).prepare) << "not in deficit";
    in = winter_ahead();
    in.expenses_monthly = 400000;
    EXPECT_FALSE(sim::decide_season_plan(rules(), in).prepare) << "not out of the reserve";
    EXPECT_FALSE(sim::can_spend_on_preparation(rules(), 0, 100, 0, 0, 0)) << "nothing to spend";
}

// Once the season has begun, only from a stock that can spare it.
TEST(ArmyCampaign, APreparationCanComeTooLate) {
    sim::SeasonPlanInput in = winter_ahead();
    in.months_to_danger = 0;
    in.can_quarter = false;
    sim::SeasonPlan plan = sim::decide_season_plan(rules(), in);
    EXPECT_FALSE(plan.prepare);
    EXPECT_STREQ(plan.refused, "too_late");
    in.plenty_of_stock = true;
    EXPECT_TRUE(sim::decide_season_plan(rules(), in).prepare);
}

TEST(ArmyCampaign, APreparationMustBeWorthItsCost) {
    sim::SeasonPlanInput in = winter_ahead();
    in.can_quarter = false;
    in.cost_prepare = 20000;
    in.treasury = 100000000;
    const sim::SeasonPlan plan = sim::decide_season_plan(rules(), in);
    EXPECT_FALSE(plan.prepare);
    EXPECT_STREQ(plan.refused, "not_worth_it");
}

TEST(ArmyCampaign, ForTooLittleRoomItLooksForAnotherProvince) {
    sim::SeasonPlanInput in = winter_ahead();
    in.months_to_danger = 1;
    in.room = 300;
    EXPECT_TRUE(sim::decide_season_plan(rules(), in).look_for_room);
    in.room = 900;
    EXPECT_FALSE(sim::decide_season_plan(rules(), in).look_for_room);
}

// Bought for what can be found: half the level with wood and no cloth, and half... of nothing but the wood's price.
TEST(ArmyCampaign, APreparationIsBoughtForWhatCanBeFound) {
    const World w = of_months(kArctic);
    Field f = field(w, {1444, 9, 1}, "AAA", {"infantry", "infantry"}, true);
    sim::GameState& s = f.s->state();
    s.countries["AAA"].treasury = 100000000;
    s.province_goods["a"].goods["wood"].stock = 100000;
    s.province_goods["a"].goods["cloth"].stock = 0;
    const std::int64_t cost = sim::preparation_cost(s, f.rules, f.army(), CampaignPreparation::Cold);
    EXPECT_EQ(cost, sim::preparation_cost(s, f.rules, f.army(), CampaignPreparation::Fuel)) << "no cloth, no cloth on the bill";
    ASSERT_TRUE(sim::prepare_campaign(s, f.rules, *w.graph, f.id, CampaignPreparation::Cold, false).ok);
    EXPECT_EQ(f.army().campaign.prepared_cold, rules().prepare_cold_wood_share);
    EXPECT_EQ(s.province_goods["a"].goods["wood"].stock, 100000 - rules().prepare_cold_wood * 2);
    EXPECT_EQ(s.campaign_due.at("AAA").preparation, cost);
    // With nothing at all: refused, and nothing on the bill.
    Field g = field(w, {1444, 9, 1}, "AAA", {"infantry", "infantry"}, true);
    g.s->state().countries["AAA"].treasury = 100000000;
    g.s->state().province_goods["a"].goods["wood"].stock = 0;
    g.s->state().province_goods["a"].goods["cloth"].stock = 0;
    EXPECT_FALSE(sim::can_prepare(g.s->state(), g.rules, *w.graph, g.id, CampaignPreparation::Cold).ok);
    // Stocking wood does not undo a better preparation already made.
    s.armies.at(f.id).campaign.prepared_cold = 900;
    ASSERT_TRUE(sim::prepare_campaign(s, f.rules, *w.graph, f.id, CampaignPreparation::Fuel, false).ok);
    EXPECT_EQ(f.army().campaign.prepared_cold, 900);
}

// In a whole simulation, in peace, with no war in sight: ahead of the arctic winter, not during it, and once.
TEST(ArmyCampaign, InPeaceTheAiPreparesAheadOfTheWinter) {
    const World w = of_months(kArctic);
    sim::MilitaryRules m = real_rules();
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = sim::Date{1444, 8, 20};
    sim::Simulation s(one_state({"a", "b"}), setup);
    const sim::EconomyRules e = economy_rules();
    sim::install_economy(s, e, nullptr);
    sim::install_military(s, m, w.graph);
    sim::install_military_ai(s, e, m, w.graph);
    s.state().countries["AAA"].treasury = 100000000;
    s.state().provinces["a"].development = 30;
    s.state().provinces["b"].development = 30;
    s.state().provinces["b"].development = 6;  // in open country: a city's roof would spare it most of the risk (E4.5)
    s.state().province_goods["b"].goods["cloth"].stock = 0;  // as in most of the real world: there is hardly any to be found
    s.state().province_goods["b"].goods["wood"].stock = 50000000;
    const std::uint64_t id = sim::place_army_for_tests(s.state(), m, "AAA", "b", {"infantry", "infantry"});
    int first = -1, count = 0, last_day = sim::kNotPrepared;
    for (int d = 0; d < 330; ++d) {
        s.advance(1);
        const int on = s.state().armies.at(id).campaign.prepared_on;
        if (on != last_day) {
            ++count;
            last_day = on;
            if (first < 0) first = sim::from_serial(s.state().today).month;
        }
    }
    EXPECT_GE(count, 1);
    EXPECT_LE(count, 3) << "it does not buy the same again and again";
    EXPECT_TRUE(first >= 8 && first <= 11) << "prepared in month " << first;
    std::string seen;
    for (const auto& [key, value] : s.state().ai_diagnostics)
        if (key.rfind("season:", 0) == 0) seen += " " + key + "=" + std::to_string(value);
    EXPECT_GT(s.state().ai_diagnostics["season:peace_prepared"], 0) << seen;
}

// Against what it will meet, from what can be expected.
TEST(ArmyCampaign, ThePlanPicksTheRiskAhead) {
    const auto hot_year = year_of(38, 46, 2);
    const World hot = make_world({{"a", 0, hot_year}, {"b", 1, hot_year}}, {{0, 1}});
    Field f = field(hot, {1444, 4, 20}, "AAA", {"infantry", "infantry"}, true);
    f.s->state().countries["AAA"].treasury = 100000000;
    const sim::Ledger accounts = sim::forecast(f.s->state(), economy_rules(), "AAA");
    const sim::SeasonPlan heat = sim::season_plan(f.s->state(), f.rules, *hot.graph, f.army(), accounts);
    EXPECT_TRUE(heat.against_heat);
    const World cold = of_months(kArctic);
    Field g = field(cold, {1444, 9, 20}, "AAA", {"infantry", "infantry"}, true);
    g.s->state().countries["AAA"].treasury = 100000000;
    const sim::SeasonPlan frost = sim::season_plan(g.s->state(), g.rules, *cold.graph, g.army(), sim::forecast(g.s->state(), economy_rules(), "AAA"));
    EXPECT_FALSE(frost.against_heat);
    EXPECT_GE(frost.months_to_danger, 0);
}

// The forecast is the reference climate: this year's anomaly is not known beforehand.
TEST(ArmyCampaign, RealTheForecastDoesNotKnowTheAnomaly) {
    const auto graph = real_graph_for_outlook();
    if (!graph) GTEST_SKIP() << "environment not imported";
    const int v = graph->index("deu_bayern");
    ASSERT_GE(v, 0);
    int different = 0;
    for (int year = 1445; year < 1600; year += 5) {
        const int day = day_of(year, 1, 15);
        if (graph->time_model()->forecast_day(v, day).low != graph->time_model()->thermal_day(v, -1, day).low) ++different;
        EXPECT_EQ(graph->time_model()->forecast_day(v, day).low, graph->time_model()->forecast_day(v, day_of(1445, 1, 15)).low) << "the same January every year";
    }
    EXPECT_GT(different, 0) << "the actual years do differ from it";
}

// Division: every ton accounted for, by the men, in any way it is done.
TEST(ArmyCampaign, DividingAnArmySharesWhatItCarries) {
    const World w = of_months(kMild);
    Field f = field(w, {1444, 5, 1}, "AAA", {"infantry", "infantry", "infantry", "infantry"});
    sim::GameState& s = f.s->state();
    sim::Army& a = s.armies.at(f.id);
    a.campaign.provisions = 40003;
    a.campaign.prepared_cold = 800;
    a.campaign.prepared_heat = 300;
    a.campaign.prepared_on = s.today;
    std::uint64_t half = 0;
    ASSERT_TRUE(sim::split_army(s, f.id, &half, false).ok);
    const auto total = [&] {
        std::int64_t all = 0;
        for (const auto& [id, x] : s.armies) all += x.campaign.provisions;
        return all;
    };
    EXPECT_EQ(total(), 40003) << "half of the army";
    EXPECT_EQ(s.armies.at(half).campaign.provisions, 20001);
    EXPECT_EQ(s.armies.at(f.id).campaign.provisions, 20002) << "the rest of the division stays with the first";
    EXPECT_EQ(s.armies.at(half).campaign.prepared_cold, 800) << "a preparation is of each man";
    EXPECT_EQ(s.armies.at(half).campaign.prepared_on, s.today);
    // A single regiment, then another group.
    std::uint64_t one = 0, other = 0;
    ASSERT_TRUE(sim::detach_regiment(s, f.id, s.armies.at(f.id).regiments.front().id, &one, false).ok);
    EXPECT_EQ(total(), 40003);
    EXPECT_EQ(s.armies.at(one).campaign.provisions, 10001);
    ASSERT_TRUE(sim::detach_regiment(s, half, s.armies.at(half).regiments.front().id, &other, false).ok);
    EXPECT_EQ(total(), 40003) << "several groups";
    // And back: the same whole, the same preparation.
    ASSERT_TRUE(sim::merge_armies(s, f.id, one, false).ok);
    ASSERT_TRUE(sim::merge_armies(s, f.id, other, false).ok);
    ASSERT_TRUE(sim::merge_armies(s, f.id, half, false).ok);
    EXPECT_EQ(s.armies.at(f.id).campaign.provisions, 40003);
    EXPECT_EQ(s.armies.at(f.id).campaign.prepared_cold, 800);
    EXPECT_EQ(s.armies.size(), 1u);
}

// Fatigue and exposure are not wiped, and the bill of the month is the same.
TEST(ArmyCampaign, DividingAndJoiningKeepTheStateOfTheMen) {
    const World w = of_months(kMild);
    Field f = field(w, {1444, 5, 1}, "AAA", {"infantry", "infantry"});
    sim::GameState& s = f.s->state();
    sim::Army& a = s.armies.at(f.id);
    a.fatigue.level = 40000;
    a.exposure.cold = 30000;
    a.campaign.wood = 900;
    std::uint64_t part = 0;
    ASSERT_TRUE(sim::split_army(s, f.id, &part, false).ok);
    EXPECT_EQ(s.armies.at(part).fatigue.level, 40000);
    EXPECT_EQ(s.armies.at(part).exposure.cold, 30000);
    EXPECT_EQ(s.armies.at(part).campaign.wood + s.armies.at(f.id).campaign.wood, 900) << "asked for once";
    ASSERT_TRUE(sim::merge_armies(s, f.id, part, false).ok);
    EXPECT_EQ(s.armies.at(f.id).fatigue.level, 40000);
    EXPECT_EQ(s.armies.at(f.id).exposure.cold, 30000);
    EXPECT_EQ(s.armies.at(f.id).campaign.wood, 900);
}

// Different preparations are weighted by the men: joining makes no preparation out of nothing.
TEST(ArmyCampaign, JoiningWeighsThePreparationsByTheMen) {
    const World w = of_months(kMild);
    Field f = field(w, {1444, 5, 1}, "AAA", {"infantry", "infantry", "infantry"});
    sim::GameState& s = f.s->state();
    const std::uint64_t other = sim::place_army_for_tests(s, f.rules, "AAA", "a", {"infantry"});
    s.armies.at(f.id).campaign.prepared_cold = 800;
    s.armies.at(other).campaign.prepared_cold = 0;
    s.armies.at(other).campaign.prepared_heat = 400;
    ASSERT_TRUE(sim::merge_armies(s, f.id, other, false).ok);
    EXPECT_EQ(f.army().campaign.prepared_cold, 600);
    EXPECT_EQ(f.army().campaign.prepared_heat, 100);
}

// Both under one roof stay under it; one out of two has to go in again.
TEST(ArmyCampaign, JoiningKeepsQuartersOnlyIfBothWereIn) {
    const World w = of_months(kMild);
    Field f = field(w, {1444, 5, 1}, "AAA", {"infantry"});
    sim::GameState& s = f.s->state();
    const std::uint64_t b = sim::place_army_for_tests(s, f.rules, "AAA", "a", {"infantry"});
    const std::uint64_t c = sim::place_army_for_tests(s, f.rules, "AAA", "a", {"infantry"});
    ASSERT_TRUE(sim::enter_quarters(s, f.rules, *w.graph, f.id, false).ok);
    ASSERT_TRUE(sim::enter_quarters(s, f.rules, *w.graph, b, false).ok);
    ASSERT_TRUE(sim::merge_armies(s, f.id, b, false).ok);
    EXPECT_TRUE(f.army().campaign.quarters);
    ASSERT_TRUE(sim::merge_armies(s, f.id, c, false).ok);
    EXPECT_FALSE(f.army().campaign.quarters);
}

// The room is the province's: dividing an army does not make more of it.
TEST(ArmyCampaign, DividingDoesNotMakeRoomInQuarters) {
    const World w = of_months(kArctic);
    Field whole = field(w, {1444, 12, 1}, "AAA", std::vector<std::string>(8, "infantry"), false, 2);  // 8000 men, room for 600
    sim::GameState& s = whole.s->state();
    ASSERT_TRUE(sim::enter_quarters(s, whole.rules, *w.graph, whole.id, false).ok);
    const auto view_whole = sim::army_campaign_view(s, nullptr, whole.rules, *w.graph, whole.army());
    std::uint64_t part = 0;
    ASSERT_TRUE(sim::split_army(s, whole.id, &part, false).ok);
    EXPECT_TRUE(s.armies.at(part).campaign.quarters) << "the same roof";
    const auto a = sim::army_campaign_view(s, nullptr, whole.rules, *w.graph, s.armies.at(whole.id));
    const auto b = sim::army_campaign_view(s, nullptr, whole.rules, *w.graph, s.armies.at(part));
    EXPECT_EQ(a.lodged, view_whole.lodged);
    EXPECT_EQ(b.lodged, view_whole.lodged);
    EXPECT_LT(view_whole.lodged, 100);
}

// Unpaid lodging is no lodging.
TEST(ArmyCampaign, QuartersThatCannotBePaidEnd) {
    const World w = of_months(kArctic);
    Field f = field(w, {1444, 12, 1}, "AAA", {"infantry", "infantry"}, true);
    sim::GameState& s = f.s->state();
    s.countries["AAA"].treasury = 100000000;
    ASSERT_TRUE(sim::enter_quarters(s, f.rules, *w.graph, f.id, false).ok);
    s.countries["AAA"].treasury = -100000000;
    f.s->advance(31);
    EXPECT_FALSE(f.army().campaign.quarters);
}

// What an army that is disbanded carried is not lost, and is not made either.
TEST(ArmyCampaign, DisbandingGivesBackWhatItCarried) {
    const World w = of_months(kMild);
    Field f = field(w, {1444, 5, 1}, "AAA", {"infantry"}, true);
    sim::GameState& s = f.s->state();
    auto& grain = s.province_goods["a"].goods["grain"];
    grain.stock = 1000;
    s.armies.at(f.id).campaign.provisions = 500;
    ASSERT_TRUE(sim::disband(s, f.id, false).ok);
    EXPECT_EQ(grain.stock, 1500);
    EXPECT_EQ(grain.foraged, -500) << "the goods equation still balances";
}

// Wood from the market of its lands, what their people need left alone; none from foreign lands.
TEST(ArmyCampaign, ArmiesBuyFromTheirMarketBeyondThePeoplesReserve) {
    const World w = of_months(kArctic);
    Field f = field(w, {1444, 1, 1}, "AAA", {"infantry", "infantry"}, true);
    sim::GameState& s = f.s->state();
    s.countries["AAA"].treasury = 100000000;
    s.province_goods["a"].market = "m";
    s.province_goods["b"].market = "m";
    s.province_goods["a"].goods["wood"].stock = 0;
    s.province_goods["a"].goods["cloth"].stock = 0;
    auto& far_wood = s.province_goods["b"].goods["wood"];
    far_wood.stock = 100000;
    far_wood.demand = 40000;  // the reserve is a month of this
    const std::int64_t before = far_wood.stock;
    f.s->advance(31);
    EXPECT_LT(far_wood.stock, before);
    EXPECT_GE(far_wood.stock, 40000);
    EXPECT_GT(f.army().campaign.provided, 0);
}

TEST(ArmyCampaign, DiagnosticsChangeNothingAndCount) {
    const World w = make_world({{"a", 0, kArctic}, {"b", 2, kMild}}, {{0, 1}});
    const auto run = [&](bool watched, std::shared_ptr<sim::CampaignDiagnostics>* out) {
        Field f = field(w, {1444, 10, 1}, "AAA", {"infantry", "cavalry"}, true);
        sim::GameState& s = f.s->state();
        if (watched) {
            s.campaign_diagnostics = std::make_shared<sim::CampaignDiagnostics>();
            if (out) *out = s.campaign_diagnostics;
        }
        s.countries["AAA"].treasury = 100000000;
        s.province_goods["a"].goods["wood"].stock = 1000;
        EXPECT_TRUE(sim::enter_quarters(s, f.rules, *w.graph, f.id, false).ok);
        f.s->advance(100);
        return f.s->checksum();
    };
    std::shared_ptr<sim::CampaignDiagnostics> d;
    EXPECT_EQ(run(false, nullptr), run(true, &d));
    ASSERT_TRUE(d);
    const auto& wood = d->goods.at("wood");
    EXPECT_GT(wood.asked, 0);
    EXPECT_EQ(wood.asked, wood.bought + wood.unmet_no_stock + wood.unmet_no_money) << "every ton asked for is accounted for";
    EXPECT_GT(wood.army_months_short, 0);
    EXPECT_EQ(d->counters["quarters_entered"], 1);
    EXPECT_FALSE(d->months.empty());
}

// 21.
TEST(ArmyCampaign, TwoRunsAreIdentical) {
    const World w = make_world({{"a", 0, kArctic}, {"b", 2, kMild}}, {{0, 1}});
    const auto run = [&] {
        Field f = field(w, {1444, 10, 1}, "AAA", {"infantry", "cavalry"}, true);
        sim::GameState& s = f.s->state();
        s.countries["AAA"].treasury = 100000000;
        EXPECT_TRUE(sim::enter_quarters(s, f.rules, *w.graph, f.id, false).ok);
        f.s->advance(100);
        EXPECT_TRUE(sim::leave_quarters(s, f.id, false).ok);
        EXPECT_TRUE(sim::order_move(s, f.rules, *w.graph, f.id, "b", false).ok);
        f.s->advance(120);
        return f.s->checksum();
    };
    EXPECT_EQ(run(), run());
}

// Joining neither makes nor loses anything.
TEST(ArmyCampaign, JoiningKeepsWhatIsCarried) {
    const World w = of_months(kMild);
    Field f = field(w, {1444, 5, 1}, "AAA", {"infantry", "infantry"});
    sim::GameState& s = f.s->state();
    const std::uint64_t other = sim::place_army_for_tests(s, f.rules, "AAA", "a", {"infantry", "infantry"});
    s.armies.at(f.id).campaign.provisions = 1000;
    s.armies.at(other).campaign.provisions = 500;
    s.armies.at(f.id).campaign.prepared_cold = 1000;
    ASSERT_TRUE(sim::merge_armies(s, f.id, other, false).ok);
    EXPECT_EQ(f.army().campaign.provisions, 1500);
    EXPECT_EQ(f.army().campaign.prepared_cold, 500);
}

TEST(ArmyCampaign, RulesAreClassifiedAndChecked) {
    EXPECT_TRUE(rules().enabled);
    EXPECT_EQ(sim::check_campaign(rules()), nullptr);
    CampaignRules bad = rules();
    bad.lodging_per_1000 = 0;
    EXPECT_NE(sim::check_campaign(bad), nullptr) << "quarters must not be free";
    bad = rules();
    bad.max_offset = 3000;
    EXPECT_NE(sim::check_campaign(bad), nullptr) << "the worst cold must always bite";
    std::ifstream in(kRoot / "data/rules/military.json");
    auto j = nlohmann::json::parse(in);
    // The base prices are those of the goods, and the ration that of the goods: derived, not copied by eye.
    std::ifstream gin(kRoot / "data/rules/goods.json");
    const auto goods = nlohmann::json::parse(gin);
    for (const auto& g : goods.at("catalog")) {
        const std::string id = g.at("id");
        if (id == "grain") {
            EXPECT_DOUBLE_EQ(g.at("base_price").get<double>(), j.at("campaign").at("price_grain").get<double>());
            EXPECT_DOUBLE_EQ(g.at("demand").at("army_per_1000_men").get<double>(), j.at("campaign").at("ration_t_per_1000").get<double>());
        }
        if (id == "wood") EXPECT_DOUBLE_EQ(g.at("base_price").get<double>(), j.at("campaign").at("price_wood").get<double>());
        if (id == "cloth") EXPECT_DOUBLE_EQ(g.at("base_price").get<double>(), j.at("campaign").at("price_cloth").get<double>());
    }
    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e44_rules";
    std::filesystem::create_directories(dir);
    j["campaign"]["classification"].erase("fuel_t_per_1000");
    std::ofstream(dir / "military.json") << j.dump();
    aeternum::geo::IssueLog log;
    EXPECT_FALSE(sim::load_military_rules(dir / "military.json", log).has_value());
    std::filesystem::remove_all(dir);
}

// --- the real data ---------------------------------------------------------------------

namespace {
std::shared_ptr<sim::MovementGraph> real_graph() {
    static std::shared_ptr<sim::MovementGraph> graph;
    static bool tried = false;
    if (tried) return graph;
    tried = true;
    std::string error;
    const auto map = world::read_world_map(kRoot / "data/geo/build/world.aegeo", error);
    if (!map) return nullptr;
    auto g = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    aeternum::geo::IssueLog log;
    sim::attach_movement_environment(*g, kRoot, real_rules().movement_environment, log);
    if (g->time_model()) graph = g;
    return graph;
}
}  // namespace

// The real Januaries and Julys of Sweden, Sicily's neighbours, Upper Egypt.
TEST(ArmyCampaign, RealRegionsCostDifferently) {
    const auto graph = real_graph();
    if (!graph) GTEST_SKIP() << "environment not imported";
    const auto bill = [&](const char* id, int month) {
        const int v = graph->index(id);
        EXPECT_GE(v, 0) << id;
        const int day = day_of(1400, month, 15);
        const ThermalDay t = graph->time_model()->thermal_day(v, -1, day);
        return costs_at(t, 10000, 10000, graph->time_model()->harshness_permille(v, day)).total();
    };
    EXPECT_GT(bill("swe_vastmanland", 1), 3 * bill("esp_sevilla", 1));
    EXPECT_GT(bill("swe_vastmanland", 1), bill("swe_vastmanland", 7));
    EXPECT_GT(bill("egy_aswan", 7), bill("deu_bayern", 7)) << "no universal discount for summer";
}

// 20.
TEST(ArmyCampaign, RealSaveAndLoadKeepTheCampaign) {
    const auto graph = real_graph();
    if (!graph) GTEST_SKIP() << "environment not imported";
    const sim::MilitaryRules m = real_rules();
    aeternum::geo::IssueLog log;
    auto campaign = world::load_campaign(kRoot / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(campaign.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.start = sim::Date{1444, 11, 20};
    sim::Simulation s(std::move(*campaign), setup);
    sim::install_core_rules(s);
    const sim::EconomyRules e = economy_rules();
    sim::install_economy(s, e, nullptr);
    sim::install_military(s, m, graph);
    const std::string home = s.state().campaign.nation("VEN")->capital;
    const std::uint64_t id = sim::place_army_for_tests(s.state(), m, "VEN", home, {"infantry", "cavalry"});
    ASSERT_TRUE(sim::enter_quarters(s.state(), m, *graph, id, false).ok);
    s.state().countries["VEN"].treasury += 100000000;
    (void)sim::prepare_campaign(s.state(), m, *graph, id, CampaignPreparation::Provisions, false);
    s.advance(40);
    const sim::Army before = s.state().armies.at(id);
    ASSERT_TRUE(before.campaign.quarters);
    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e44_save";
    std::filesystem::create_directories(dir);
    std::string error;
    std::vector<std::string> warnings;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "quarters.json", error)) << error;
    auto back = sim::load_save(dir / "quarters.json", kRoot, error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_TRUE(warnings.empty());
    sim::install_core_rules(*back);
    sim::install_economy(*back, e, nullptr);
    sim::install_military(*back, m, graph);
    const sim::Army& loaded = back->state().armies.at(id);
    EXPECT_TRUE(loaded.campaign.quarters);
    EXPECT_EQ(loaded.campaign.prepared_on, before.campaign.prepared_on);
    EXPECT_EQ(loaded.campaign.provisions, before.campaign.provisions);
    EXPECT_EQ(loaded.campaign.wood, before.campaign.wood);
    EXPECT_EQ(back->checksum(), s.checksum());
    s.advance(60);
    back->advance(60);
    EXPECT_EQ(back->checksum(), s.checksum());
    std::filesystem::remove_all(dir);
}

// An older save: no quarters, nothing owed, and its checksum holds.
// E4.4.1: saved with an army just divided, in quarters, with what it carries: both halves, as they were.
TEST(ArmyCampaign, RealADividedArmySurvivesASave) {
    const auto graph = real_graph();
    if (!graph) GTEST_SKIP() << "environment not imported";
    const sim::MilitaryRules m = real_rules();
    aeternum::geo::IssueLog log;
    auto campaign = world::load_campaign(kRoot / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(campaign.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.start = sim::Date{1444, 11, 20};
    sim::Simulation s(std::move(*campaign), setup);
    sim::install_core_rules(s);
    const sim::EconomyRules e = economy_rules();
    sim::install_economy(s, e, nullptr);
    sim::install_military(s, m, graph);
    const std::uint64_t id = sim::place_army_for_tests(s.state(), m, "VEN", s.state().campaign.nation("VEN")->capital, {"infantry", "infantry", "infantry"});
    s.state().armies.at(id).campaign.provisions = 30001;
    s.state().armies.at(id).campaign.prepared_cold = 700;
    s.state().armies.at(id).campaign.prepared_on = s.state().today;
    std::uint64_t part = 0;
    ASSERT_TRUE(sim::split_army(s.state(), id, &part, false).ok);
    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e441_split";
    std::filesystem::create_directories(dir);
    std::string error;
    std::vector<std::string> warnings;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "split.json", error)) << error;
    auto back = sim::load_save(dir / "split.json", kRoot, error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    const auto& a = back->state().armies.at(id).campaign;
    const auto& b = back->state().armies.at(part).campaign;
    EXPECT_EQ(a.provisions + b.provisions, 30001);
    EXPECT_EQ(b.provisions, s.state().armies.at(part).campaign.provisions);
    EXPECT_EQ(a.prepared_cold, 700);
    EXPECT_EQ(b.prepared_cold, 700);
    EXPECT_EQ(b.prepared_on, s.state().today);
    EXPECT_EQ(back->checksum(), s.checksum());
    std::filesystem::remove_all(dir);
}

TEST(ArmyCampaign, RealAnOlderSaveLoadsWithNothingOwed) {
    const auto graph = real_graph();
    if (!graph) GTEST_SKIP() << "environment not imported";
    sim::MilitaryRules off = real_rules();
    off.campaign.enabled = false;
    aeternum::geo::IssueLog log;
    auto campaign = world::load_campaign(kRoot / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(campaign.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(std::move(*campaign), setup);
    sim::install_core_rules(s);
    sim::install_military(s, off, graph);
    const std::uint64_t id = sim::place_army_for_tests(s.state(), off, "VEN", s.state().campaign.nation("VEN")->capital, {"infantry"});
    s.advance(5);
    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e44_old";
    std::filesystem::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "old.json", error)) << error;
    nlohmann::json j;
    {
        std::ifstream in(dir / "old.json");
        in >> j;
    }
    j["meta"]["format"] = 22;
    for (auto& a : j["state"]["armies"]) a["campaign"].erase("prepared_on");
    j["state"].erase("campaign_due");
    j["state"].erase("campaign_paid");
    for (auto& a : j["state"]["armies"]) a.erase("campaign");
    {
        std::ofstream out(dir / "old.json");
        out << j.dump();
    }
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "old.json", kRoot, error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_TRUE(back->state().armies.at(id).campaign.idle());
    EXPECT_EQ(back->checksum(), s.checksum());
    std::filesystem::remove_all(dir);
}

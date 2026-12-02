#pragma once
// E4.5.2 and E4.5.3: a siege in its season and its place; a city an army can use, as far as it stands; the stock
// and the structures an owner may destroy before the enemy comes; the years it takes to rebuild them
// (docs/military.md, "Assedi e ambiente", "Città e terra bruciata").
//
// The data have no settlements: what the game knows of a place is whether it is the documented capital of a
// state, and how developed it is. So a capital is a city; a province above town_development counts as a town; any
// other province has no town, and none is invented. Devastation works on what the model has: the real stocks of the
// goods and ProvinceEconomy::development, from which production, income, garrison and room already follow.

#include <memory>
#include <string>

#include "sim/military.hpp"

namespace aeternum::sim {

enum class UrbanClass { None, Town, Capital };
[[nodiscard]] UrbanClass urban_class(const GameState& state, const WarRules& rules, const std::string& province);
enum class CityTier { Intact, Damaged, Devastated, Ruined };
[[nodiscard]] CityTier city_tier(const WarRules& rules, int integrity);
[[nodiscard]] const char* city_tier_name(CityTier tier);  // Italian, for the interface
[[nodiscard]] int city_integrity(const GameState& state, const std::string& province);
// Men it can shelter, as it stands now. 0 with no town.
[[nodiscard]] int city_capacity(const GameState& state, const WarRules& rules, const std::string& province);

// What a place gives an army standing in it, under its state's control. 0 anywhere else. Thousandths of the whole
// effect: the share of its men there is room for, times what stands of the city.
[[nodiscard]] int city_shelter(const GameState& state, const WarRules& rules, const Army& army);
// A regiment may be refitted in a city its state holds, even one taken, if enough of it stands.
[[nodiscard]] bool city_can_refit(const GameState& state, const Army& army);
// On the monthly recovery of morale: the city, the ruler's presence or absence, the court on the road.
[[nodiscard]] int war_morale_permille(const GameState& state, const WarRules& rules, const Army& army);

// The pace of a siege, thousandths: ground, season and height (E4.1's harshness), the cold and the heat the besiegers
// work in, how tired they are. Their losses to the climate stay E4.3's: this is only how much work gets done.
[[nodiscard]] int siege_pace_permille(const WarRules& rules, int harshness_permille, int cold_severity, int heat_severity, int fatigue_level);
[[nodiscard]] int siege_pace_today(const GameState& state, const MilitaryRules& rules, const MovementGraph& graph, const std::string& province, const std::string& besieger);

// --- scorched earth -----------------------------------------------------------------------------------
[[nodiscard]] int max_scorch_level(const GameState& state, const WarRules& rules, const std::string& province);
// What carrying it out would cost, d.c. thousandths. Paid at the next close of the accounts, with everything else.
[[nodiscard]] std::int64_t scorch_cost(const GameState& state, const WarRules& rules, const std::string& province, int level);
[[nodiscard]] ActionResult can_order_scorch(const GameState& state, const MilitaryRules& rules, const std::string& tag, const std::string& province, int level);
ActionResult order_scorch(GameState& state, const MilitaryRules& rules, const std::string& tag, const std::string& province, int level, bool record = true);
ActionResult cancel_scorch(GameState& state, const std::string& tag, const std::string& province, bool record = true);
// --- rebuilding -------------------------------------------------------------------------------------
struct RebuildView {
    int integrity = 1000, per_month = 0, months_left = 0;
    std::int64_t monthly_cost = 0;  // with the investment
    bool invest = false, can_rebuild = false;
};
[[nodiscard]] RebuildView rebuild_view(const GameState& state, const WarRules& rules, const std::string& province);
ActionResult set_rebuild_investment(GameState& state, const std::string& tag, const std::string& province, bool invest);

// Monthly, after the markets: garrisons, orders, rebuilding, what armies take from cities, the AI's scorched earth.
void install_war_city(Simulation& simulation, const MilitaryRules& rules, std::shared_ptr<const MovementGraph> graph);

}  // namespace aeternum::sim

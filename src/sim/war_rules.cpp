#include "sim/war_rules.hpp"

#include <cmath>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace aeternum::sim {

namespace {
using nlohmann::json;
struct Value {
    const char* name;
    int WarRules::*field;
    int scale;  // 1: as it is (days, months, points); 1000: a share, in thousandths
};
const std::vector<Value>& values() {
    static const std::vector<Value> all = {
        {"ai_peace_min_months", &WarRules::ai_peace_min_months, 1}, {"ai_peace_every_months", &WarRules::ai_peace_every_months, 1},
        {"ai_min_score", &WarRules::ai_min_score, 1}, {"ai_siege_wait_days", &WarRules::ai_siege_wait_days, 1}, {"demand_share", &WarRules::demand_share, 1000},
        {"occupation_weight", &WarRules::occupation_weight, 1000}, {"capital_points", &WarRules::capital_points, 1},
        {"goal_points", &WarRules::goal_points, 1}, {"battle_points", &WarRules::battle_points, 1}, {"loss_points", &WarRules::loss_points, 1},
        {"strength_points", &WarRules::strength_points, 1}, {"ally_points", &WarRules::ally_points, 1}, {"economy_points", &WarRules::economy_points, 1},
        {"captive_points", &WarRules::captive_points, 1}, {"exhaustion_months", &WarRules::exhaustion_months, 1},
        {"cost_vassal", &WarRules::cost_vassal, 1}, {"cost_union", &WarRules::cost_union, 1}, {"cost_independence", &WarRules::cost_independence, 1},
        {"cost_release", &WarRules::cost_release, 1}, {"cost_cede_factor", &WarRules::cost_cede_factor, 1000},
        {"cost_reparations_month", &WarRules::cost_reparations_month, 1000}, {"tolerance_exhaustion", &WarRules::tolerance_exhaustion, 1},
        {"tolerance_capital", &WarRules::tolerance_capital, 1}, {"tolerance_broke", &WarRules::tolerance_broke, 1},
        {"capacity_loss_full", &WarRules::capacity_loss_full, 1000}, {"capacity_battle_full", &WarRules::capacity_battle_full, 1000}, {"weariness_months", &WarRules::weariness_months, 1},
        {"weariness_rich", &WarRules::weariness_rich, 1000}, {"weariness_money", &WarRules::weariness_money, 1}, {"weariness_money_months", &WarRules::weariness_money_months, 1},
        {"weariness_occupied", &WarRules::weariness_occupied, 1}, {"weariness_losses", &WarRules::weariness_losses, 1}, {"weariness_unstable", &WarRules::weariness_unstable, 1},
        {"tolerance_weariness", &WarRules::tolerance_weariness, 1}, {"resolve_points", &WarRules::resolve_points, 1}, {"resolve_land", &WarRules::resolve_land, 1000},
        {"resolve_army", &WarRules::resolve_army, 1000}, {"resolve_money", &WarRules::resolve_money, 1000}, {"resolve_size", &WarRules::resolve_size, 1000}, {"resolve_ally_men", &WarRules::resolve_ally_men, 1000},
        {"press_momentum", &WarRules::press_momentum, 1}, {"press_max_weariness", &WarRules::press_max_weariness, 1000}, {"press_superiority", &WarRules::press_superiority, 1000},
        {"idle_peace_months", &WarRules::idle_peace_months, 1}, {"idle_unarmed_months", &WarRules::idle_unarmed_months, 1}, {"cost_province_min", &WarRules::cost_province_min, 1}, {"cost_capital_factor", &WarRules::cost_capital_factor, 1000},
        {"cost_town_factor", &WarRules::cost_town_factor, 1000}, {"cost_off_goal", &WarRules::cost_off_goal, 1000}, {"cost_abdication", &WarRules::cost_abdication, 1}, {"cost_annex", &WarRules::cost_annex, 1},
        {"cost_common_ruler", &WarRules::cost_common_ruler, 1}, {"union_incorporate_years", &WarRules::union_incorporate_years, 1},
        {"siege_ai_base_loss", &WarRules::siege_ai_base_loss, 1000}, {"siege_ai_value_loss", &WarRules::siege_ai_value_loss, 1000}, {"siege_ai_max_loss", &WarRules::siege_ai_max_loss, 1000},
        {"siege_ai_capital_value", &WarRules::siege_ai_capital_value, 1000}, {"siege_ai_goal_value", &WarRules::siege_ai_goal_value, 1000}, {"siege_ai_wait_days", &WarRules::siege_ai_wait_days, 1},
        {"siege_ai_reinforce", &WarRules::siege_ai_reinforce, 1000}, {"siege_ai_near_fall", &WarRules::siege_ai_near_fall, 1000}, {"siege_ai_horizon_days", &WarRules::siege_ai_horizon_days, 1},
        {"ai_withdraw_days", &WarRules::ai_withdraw_days, 1}, {"idle_rebuild_share", &WarRules::idle_rebuild_share, 1000},
        {"counter_min_share", &WarRules::counter_min_share, 1000}, {"offer_days", &WarRules::offer_days, 1}, {"truce_months", &WarRules::truce_months, 1},
        {"reparation_months", &WarRules::reparation_months, 1}, {"reparation_income_share", &WarRules::reparation_income_share, 1000},
        {"demob_delay_months", &WarRules::demob_delay_months, 1}, {"demob_every_months", &WarRules::demob_every_months, 1},
        {"demob_rate", &WarRules::demob_rate, 1000}, {"demob_income_share", &WarRules::demob_income_share, 1000},
        {"demob_peace_share", &WarRules::demob_peace_share, 1000}, {"demob_threat_share", &WarRules::demob_threat_share, 1000},
        {"demob_loans_factor", &WarRules::demob_loans_factor, 1000}, {"demob_provinces_per_regiment", &WarRules::demob_provinces_per_regiment, 1},
        {"siege_min_pace", &WarRules::siege_min_pace, 1000}, {"siege_cold_pace", &WarRules::siege_cold_pace, 1000}, {"siege_heat_pace", &WarRules::siege_heat_pace, 1000},
        {"siege_tired_pace", &WarRules::siege_tired_pace, 1000}, {"garrison_cold_wear", &WarRules::garrison_cold_wear, 1000},
        {"garrison_fuel_t_per_1000", &WarRules::garrison_fuel_per_1000, 1000}, {"garrison_ration_t_per_1000", &WarRules::garrison_ration_per_1000, 1000},
        {"siege_storm_damage", &WarRules::siege_storm_damage, 1000},
        {"town_development", &WarRules::town_development, 1}, {"city_men_per_development", &WarRules::city_men_per_development, 1},
        {"capital_capacity", &WarRules::capital_capacity, 1000}, {"city_recovery", &WarRules::city_recovery, 1000}, {"city_morale", &WarRules::city_morale, 1000},
        {"city_shelter_cold", &WarRules::city_shelter_cold, 1000}, {"city_shelter_heat", &WarRules::city_shelter_heat, 1000},
        {"city_provisions_months", &WarRules::city_provisions_months, 1000}, {"city_refit_integrity", &WarRules::city_refit_integrity, 1000},
        {"tier_intact", &WarRules::tier_intact, 1000}, {"tier_damaged", &WarRules::tier_damaged, 1000}, {"tier_devastated", &WarRules::tier_devastated, 1000},
        {"scorch_evacuate", &WarRules::scorch_evacuate, 1000}, {"scorch_rural_max", &WarRules::scorch_rural_max, 1}, {"scorch_late_progress", &WarRules::scorch_late_progress, 1000},
        {"rebuild_monthly", &WarRules::rebuild_monthly, 1000}, {"rebuild_invest_monthly", &WarRules::rebuild_invest_monthly, 1000},
        {"rebuild_cost_per_development", &WarRules::rebuild_cost_per_development, 1000}, {"rebuild_wood_t_per_development", &WarRules::rebuild_wood_per_development, 1000},
        {"ai_scorch_score", &WarRules::ai_scorch_score, 1}, {"ai_scorch_max_share", &WarRules::ai_scorch_max_share, 1000},
        {"ai_scorch_reserve_months", &WarRules::ai_scorch_reserve_months, 1000}, {"ai_scorch_enemy_men", &WarRules::ai_scorch_enemy_men, 1},
        {"crown_threat_progress", &WarRules::crown_threat_progress, 1000}, {"crown_stay_pace", &WarRules::crown_stay_pace, 1000}, {"crown_stay_days", &WarRules::crown_stay_days, 1},
        {"crown_stay_morale", &WarRules::crown_stay_morale, 1000}, {"crown_stay_legitimacy", &WarRules::crown_stay_legitimacy, 1000}, {"crown_flee_legitimacy", &WarRules::crown_flee_legitimacy, 1000},
        {"crown_flee_stability", &WarRules::crown_flee_stability, 1000}, {"crown_flee_pace", &WarRules::crown_flee_pace, 1000}, {"crown_flee_morale", &WarRules::crown_flee_morale, 1000},
        {"crown_coordination_days", &WarRules::crown_coordination_days, 1}, {"crown_max_flight_days", &WarRules::crown_max_flight_days, 1}, {"crown_flee_closed_progress", &WarRules::crown_flee_closed_progress, 1000}, {"crown_captive_legitimacy", &WarRules::crown_captive_legitimacy, 1000},
        {"crown_fall_escape_base", &WarRules::crown_fall_escape_base, 1000}, {"crown_fall_escape_blockade", &WarRules::crown_fall_escape_blockade, 1000}, {"crown_fall_escape_no_refuge", &WarRules::crown_fall_escape_no_refuge, 1000},
        {"crown_fall_death", &WarRules::crown_fall_death, 1000}, {"crown_fall_death_stormed", &WarRules::crown_fall_death_stormed, 1000}, {"crown_prison_death_yearly", &WarRules::crown_prison_death_yearly, 1000},
        {"crown_ransom_per_development", &WarRules::crown_ransom_per_development, 1000}, {"crown_ai_ransom_months", &WarRules::crown_ai_ransom_months, 1}, {"crown_proclaim_months", &WarRules::crown_proclaim_months, 1},
        {"crown_adult_age", &WarRules::crown_adult_age, 1}, {"crown_ai_fall_weight", &WarRules::crown_ai_fall_weight, 1}, {"crown_ai_relief_weight", &WarRules::crown_ai_relief_weight, 1},
        {"crown_ai_heir_weight", &WarRules::crown_ai_heir_weight, 1}, {"crown_ai_legitimacy_weight", &WarRules::crown_ai_legitimacy_weight, 1}, {"crown_ai_temper", &WarRules::crown_ai_temper, 1},
        {"crown_ai_no_refuge", &WarRules::crown_ai_no_refuge, 1},
    };
    return all;
}
struct Levels {
    const char* name;
    int (WarRules::*field)[4];
    int scale;
};
const std::vector<Levels>& levels() {
    static const std::vector<Levels> all = {
        {"scorch_days", &WarRules::scorch_days, 1},
        {"scorch_stock", &WarRules::scorch_stock, 1000},
        {"scorch_integrity", &WarRules::scorch_integrity, 1000},
        {"scorch_development", &WarRules::scorch_development, 1000},
        {"scorch_cost_per_development", &WarRules::scorch_cost_per_development, 1000},
        {"scorch_stability", &WarRules::scorch_stability, 1000},
    };
    return all;
}
}  // namespace

std::string read_war_rules(const std::string& text, WarRules& r) {
    const json j = json::parse(text);
    const json& classes = j.at("classification");
    for (const auto& [name, value] : classes.items()) {
        const std::string k = value.get<std::string>();
        if (k != "derived_from_data" && k != "historical_source" && k != "gameplay" && k != "provisional") return "classification of war." + name + ": unknown class " + k;
    }
    for (const auto& [name, value] : j.items()) {
        if (name.rfind('$', 0) == 0 || name == "enabled" || name == "consolidated" || name == "refined" || name == "classification") continue;
        if (!classes.contains(name)) return "no classification for war." + name;
    }
    r.enabled = j.at("enabled").get<bool>();
    r.consolidated = j.at("consolidated").get<bool>();
    r.refined = j.at("refined").get<bool>();
    for (const Value& v : values()) r.*(v.field) = static_cast<int>(std::lround(j.at(v.name).get<double>() * v.scale));
    for (const Levels& l : levels()) {
        const json& a = j.at(l.name);
        if (!a.is_array() || a.size() != 4) return std::string("war.") + l.name + ": four values, one per level";
        for (std::size_t i = 0; i < 4; ++i) (r.*(l.field))[i] = static_cast<int>(std::lround(a[i].get<double>() * l.scale));
    }
    if (const char* bad = check_war_rules(r)) return std::string("war: ") + bad;
    return {};
}

const char* check_war_rules(const WarRules& r) {
    if (r.ai_peace_every_months <= 0 || r.demob_every_months <= 0) return "a state must weigh things every so many months, at least one";
    if (r.exhaustion_months <= 0 || r.offer_days <= 0 || r.truce_months < 0) return "peace: durations out of range";
    if (r.weariness_months <= 0 || r.weariness_money_months <= 0 || r.idle_peace_months <= 0) return "weariness: durations out of range";
    if (r.capacity_loss_full <= 0 || r.capacity_battle_full <= 0) return "capacity: shares above 0";
    if (r.resolve_land + r.resolve_army + r.resolve_money + r.resolve_size != 1000) return "resolve: its four parts make the whole";
    if (r.siege_ai_horizon_days <= 0 || r.siege_ai_wait_days <= 0) return "siege_ai: durations out of range";
    if (r.demob_rate <= 0 || r.demob_rate > 1000) return "demob_rate: a share above 0, at most 1";
    if (r.demob_provinces_per_regiment <= 0) return "demob_provinces_per_regiment must be above 0";
    if (r.siege_min_pace <= 0 || r.siege_min_pace > 1000) return "siege_min_pace: no siege may stop or run faster because of the season";
    if (!(r.tier_intact > r.tier_damaged && r.tier_damaged > r.tier_devastated && r.tier_devastated > 0)) return "the tiers of a city must fall in order";
    for (int i = 0; i < 4; ++i) {
        if (r.scorch_days[i] <= 0) return "an order takes time";
        if (r.scorch_cost_per_development[i] <= 0) return "scorched earth is never free";
        if (i > 0 && (r.scorch_integrity[i] < r.scorch_integrity[i - 1] || r.scorch_development[i] < r.scorch_development[i - 1] || r.scorch_stock[i] < r.scorch_stock[i - 1])) return "a higher level does no less damage";
    }
    if (r.scorch_rural_max < 1 || r.scorch_rural_max > 4) return "scorch_rural_max: 1 to 4";
    if (r.rebuild_invest_monthly <= r.rebuild_monthly || r.rebuild_monthly <= 0) return "rebuilding: it must happen, and the investment must speed it up";
    if (r.crown_stay_days <= 0 || r.crown_stay_pace <= 0 || r.crown_stay_pace > 1000) return "the crown: the ruler's presence is limited and slows the siege";
    if (r.crown_fall_escape_base < 0 || r.crown_fall_escape_base > 1000 || r.crown_fall_death < 0 || r.crown_fall_death + r.crown_fall_death_stormed > 1000) return "the crown: chances out of range";
    return nullptr;
}

}  // namespace aeternum::sim

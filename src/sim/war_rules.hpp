#pragma once
// E4.5: data/rules/military.json, section "war". Each value is classified in that file, and a value with no
// class is refused. In thousandths where not said otherwise. No rate here comes from a historical source.

#include <string>

namespace aeternum::sim {

struct WarRules {
    bool enabled = false;  // without the section, or with --without-war: the wars of before E4.5
    bool consolidated = false;  // E4.5.1; without it, or with --without-e451: the wars of E4.5
    [[nodiscard]] bool active() const { return enabled && consolidated; }
    bool refined = false;  // E4.5.2; without it, or with --without-e452: the decisions of E4.5.1
    [[nodiscard]] bool refining() const { return active() && refined; }
    int ai_withdraw_days = 45;      // an idle army short of grain goes back to its lines if they are within this march
    int idle_rebuild_share = 250;   // of its capacity: under this, with regiments in training, a state is rebuilding, not idle
    // --- peace ---------------------------------------------------------------------------------
    int ai_peace_min_months = 12, ai_peace_every_months = 3;
    int ai_min_score = 10;          // points: under this nobody has anything to ask
    int ai_siege_wait_days = 365;   // a winner whose siege of the enemy's capital would end within this does not stop to talk
    int demand_share = 800;         // of its advantage, what the winner asks at first
    int occupation_weight = 600;    // of the war score (occupied development) in the negotiating score
    int capital_points = 15, goal_points = 10, battle_points = 10, loss_points = 10;
    int strength_points = 5, ally_points = 5, economy_points = 5, captive_points = 15;
    int exhaustion_months = 48;     // after this a white peace is always acceptable
    int cost_vassal = 40, cost_union = 30, cost_independence = 20, cost_release = 5;
    int cost_cede_factor = 1000;    // points of 100 x development / realm's
    int cost_reparations_month = 2000;  // points for a whole month of the payer's income
    int tolerance_exhaustion = 20, tolerance_capital = 10, tolerance_broke = 10;
    int counter_min_share = 500;    // of what it asked, what a winner settles for
    // --- E4.5.1: what keeps a war going, and what ends it. No minimum duration: a side that cannot go on signs at once ------
    int capacity_loss_full = 500;   // of its capacity, lost in battle: all the points of the losses
    int capacity_battle_full = 250; // of the two capacities, lost: all the points of the battles
    int weariness_months = 120;     // of the time alone, with nothing else going wrong and no money behind it
    int weariness_rich = 500;       // of the time's share, for a state whose income pays for the war
    int weariness_money = 30;       // a month, at the end of its money
    int weariness_money_months = 24;// a treasury that lasts this long is no worry yet
    int weariness_occupied = 40;    // a month, with all its land in enemy hands
    int weariness_losses = 400;     // for a whole capacity lost
    int weariness_unstable = 10;    // a month, with stability below zero
    int tolerance_weariness = 30;   // points of what it bears, when it cannot go on
    int resolve_points = 25;        // points it will not bear, with all its means standing
    int resolve_land = 300, resolve_army = 250, resolve_money = 200, resolve_size = 250;  // of the resolve, thousandths in all
    int resolve_ally_men = 500;     // of the allies' men, counted with its own
    int press_momentum = 3;         // points gained in half a year: a winner keeps at it
    int press_max_weariness = 700;  // beyond this it takes what it can get
    int press_superiority = 1200;   // its men over the enemy's, to go on for what the war was for
    int idle_peace_months = 12;     // no battle, siege or occupation for so long: a war nobody is fighting
    int idle_unarmed_months = 6;    // likewise, with neither side having a man under arms or in training
    int cost_province_min = 2;      // points: no province is a detail
    int cost_capital_factor = 2500, cost_town_factor = 1500;
    int cost_off_goal = 300;        // more, for what the war was not declared for
    int cost_abdication = 35, cost_annex = 90, cost_common_ruler = 15;
    int union_incorporate_years = 25;
    int offer_days = 30, truce_months = 60;
    int reparation_months = 60, reparation_income_share = 100;
    // --- demobilisation --------------------------------------------------------------------------
    int demob_delay_months = 3, demob_every_months = 3;
    int demob_rate = 200;           // of the excess, each month; at least one regiment
    int demob_income_share = 300;   // of the income, the most it spends on its army in peace
    int demob_peace_share = 400;    // of the regiment limit, with no threat at all
    int demob_threat_share = 600;   // of the strongest neighbour not bound to it
    int demob_loans_factor = 700;   // of what it can afford, with debts
    int demob_provinces_per_regiment = 5;  // at least one regiment for so many provinces
    // --- sieges ----------------------------------------------------------------------------------
    int siege_min_pace = 400;          // however bad the ground and the season
    int siege_cold_pace = 150;         // less pace per point of severity of the cold, on what the besiegers can dig and move
    int siege_heat_pace = 80;
    int siege_tired_pace = 400;        // less pace at a fully tired army
    int garrison_cold_wear = 500;      // more wear per point of severity, with no fuel in the stock
    int garrison_fuel_per_1000 = 3000; // milli-tonnes of wood a month per 1000 men and point of severity
    int garrison_ration_per_1000 = 10000;  // milli-tonnes of grain a month per 1000 men
    int siege_storm_damage = 150;      // of a city's structures, when it is taken by storm and not given up
    // --- cities ----------------------------------------------------------------------------------
    int town_development = 7;       // a province this developed counts as a town; a capital is always a city
    int city_men_per_development = 300;
    int capital_capacity = 2000;    // a capital holds this many times what a town of its size does
    int city_recovery = 1500;       // on the recovery of fatigue, in a whole city with room for all
    int city_morale = 1500;         // on the monthly recovery of morale, likewise
    int city_shelter_cold = 750, city_shelter_heat = 500;
    int city_provisions_months = 1000;  // what an army tops up to, from what is there and paying for it
    int city_refit_integrity = 500;     // a city under this cannot refit regiments
    int tier_intact = 800, tier_damaged = 500, tier_devastated = 200;
    // --- scorched earth, by level (index 0 = level 1) ------------------------------------------------
    int scorch_days[4] = {15, 30, 30, 45};
    int scorch_stock[4] = {0, 400, 800, 950};           // of the stock, burnt
    int scorch_evacuate = 700;                          // level 1: of the stock, carried away
    int scorch_integrity[4] = {50, 200, 500, 800};      // structures lost
    int scorch_development[4] = {0, 50, 250, 600};      // of the development, lost
    int scorch_cost_per_development[4] = {100, 200, 400, 800};  // money, d.c. thousandths, to carry out the order
    int scorch_stability[4] = {0, 200, 500, 1000};      // thousandths of a point of stability
    int scorch_rural_max = 3;                           // a province with no town has no town to raze
    int scorch_late_progress = 800;                     // of a siege: too late for any order
    // --- rebuilding ------------------------------------------------------------------------------
    int rebuild_monthly = 5;            // integrity a month, by itself, under its owner in peace
    int rebuild_invest_monthly = 25;    // with the investment
    int rebuild_cost_per_development = 400;  // d.c. thousandths a month, per point of development before the damage
    int rebuild_wood_per_development = 200;  // milli-tonnes a month, per point
    // --- the AI and scorched earth ------------------------------------------------------------------
    int ai_scorch_score = -20;          // only a state losing at least this badly
    int ai_scorch_max_share = 100;      // of the realm's development, at most, in all
    int ai_scorch_reserve_months = 3000;
    int ai_scorch_enemy_men = 3000;     // an invader smaller than this is not worth burning a province for
    // --- E4.5.1: the AI before a siege ---------------------------------------------------------------
    int siege_ai_base_loss = 100;       // of its men, what any siege is worth
    int siege_ai_value_loss = 2000;     // more, per unit of the enemy's realm the place is worth
    int siege_ai_max_loss = 800;
    int siege_ai_capital_value = 3000;  // a capital is worth so many times its development
    int siege_ai_goal_value = 2000;     // a place the war was declared for
    int siege_ai_wait_days = 120;       // how far ahead it looks for a better season
    int siege_ai_reinforce = 1500;      // how many more men it would need at most to call the others
    int siege_ai_near_fall = 700;       // of a siege: this close it goes on, if the place is worth it
    int siege_ai_horizon_days = 540;
    // --- the crown -------------------------------------------------------------------------------
    int crown_threat_progress = 150;    // of the siege, when the question arises
    int crown_stay_pace = 800;          // of the siege's pace, while the ruler is there
    int crown_stay_days = 180;
    int crown_stay_morale = 1250;       // on the morale of the armies in the capital
    int crown_stay_legitimacy = 40;
    int crown_flee_legitimacy = 80;
    int crown_flee_stability = 500;     // thousandths of a point
    int crown_flee_pace = 1100;         // of the siege's pace, once the ruler has gone
    int crown_flee_morale = 800;
    int crown_coordination_days = 60;
    int crown_max_flight_days = 40;     // the refuge must be within this
    int crown_flee_closed_progress = 900;  // of a siege: past this nobody leaves
    int crown_captive_legitimacy = 120;
    int crown_fall_escape_base = 450;   // chances at the fall of the city
    int crown_fall_escape_blockade = 250;  // less, with a city closed for over a year
    int crown_fall_escape_no_refuge = 400;
    int crown_fall_death = 150;         // of what is not an escape
    int crown_fall_death_stormed = 150; // more, taken by storm rather than surrendered
    int crown_prison_death_yearly = 40;
    int crown_ransom_per_development = 2000;  // d.c. thousandths per point of the realm's development
    int crown_ai_ransom_months = 6;     // of its income, what the AI would pay at most
    int crown_proclaim_months = 24;     // a captive this long, and an adult heir: the court proclaims it
    int crown_adult_age = 16;
    // Weights of the AI's choice, points.
    int crown_ai_fall_weight = 60, crown_ai_relief_weight = 30, crown_ai_heir_weight = 15, crown_ai_legitimacy_weight = 20, crown_ai_temper = 15, crown_ai_no_refuge = 1000;
};

// Reads the section, as JSON text; "" or what is wrong with it.
[[nodiscard]] std::string read_war_rules(const std::string& section, WarRules& rules);
[[nodiscard]] const char* check_war_rules(const WarRules& rules);

}  // namespace aeternum::sim

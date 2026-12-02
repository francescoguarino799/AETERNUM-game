#pragma once
// What keeping an army in the field costs beyond its pay, and what a state may do about it (E4.4,
// docs/military.md, "Campagne: costi, quartieri e preparazione"). Pure functions; the state is
// changed in sim/military.cpp, the choices of the AI are made in sim/ai.cpp.
//
// Nothing here repeats what exists: pay stays in Ledger::military and the grain the armies eat stays
// a requisition of the markets (hunger is its own cause of losses). What is added is what the
// conditions of a place ask for on top: fuel and clothing, bought as the wood and cloth the goods
// already are; stored fodder when there is no pasture, priced as grain because the catalogue has no
// hay; water carried where it is hot and dry; the transport of provisions over hard ground. No extra
// is a function of the calendar: January in Sicily and January in Lapland cost different things.
//
// The rates are gameplay choices: no source gives what an army burned or wore out in a month.

#include <cstdint>
#include <limits>
#include <map>
#include <string>

#include "sim/climate_exposure.hpp"

namespace aeternum::sim {

// data/rules/military.json, campaign. Each value is classified in that file.
// Quantities in thousandths of the unit of the good, money in thousandths of a ducat, shares in thousandths.
struct CampaignRules {
    // E4.4.1: switches of `aeternum_sim run`, to separate causes in the comparisons. Not in the rules file.
    bool charge_accounts = true;  // false: nothing goes on the accounts
    bool season_ai = true;        // false: the AI takes no decision by season
    bool enabled = false;  // without the section: no such costs, as before E4.4
    // A month, per 1000 men, at severity 1 of the cold (E4.3): more with the severity.
    std::int64_t fuel_per_1000 = 3000;    // tonnes of wood
    std::int64_t cloth_per_1000 = 50;     // pieces of cloth
    // Stored fodder, a month per 1000 men of the units listed, when there is no pasture at all.
    std::map<std::string, std::int64_t> fodder_per_1000{{"cavalry", 5000}};
    int pasture_from_c = 20, pasture_full_c = 100;  // tenths of a degree, monthly mean
    // Water and its carriage, a month per 1000 men, at severity 1 of the heat.
    std::int64_t water_per_1000 = 50;
    // The grain ration moved over hard ground: this share of its value, per 1.0 of harshness above 1.
    std::int64_t ration_per_1000 = 10000;  // tonnes of grain, as in goods.json army_per_1000_men
    int transport_share = 200;
    // Winter quarters.
    std::int64_t lodging_per_1000 = 100;  // money, a month, per 1000 men
    int men_per_development = 300;        // what a province can lodge; beyond it the benefits thin out
    int overcrowding_cost = 500;          // thousandths more of the lodging, per 1.0 of excess over the capacity
    int quarters_fuel = 700, quarters_fodder = 700, quarters_transport = 500;  // thousandths of those costs
    int quarters_recovery = 1500;         // thousandths of the recovery from fatigue
    int quarters_shelter_cold = 750, quarters_shelter_heat = 500;  // off the severity, thousandths, with full capacity
    // Preparation, per 1000 men, paid at once; fades by this much a month.
    std::int64_t prepare_cold_cloth = 400, prepare_cold_wood = 1000;
    std::int64_t prepare_heat_money = 150;
    std::int64_t prepare_provisions_months = 2000;  // thousandths of a month of rations carried
    int prepare_cold_offset = 500, prepare_heat_offset = 500;  // off the severity at full preparation
    int prepare_fade_monthly = 100;  // of 1000
    int max_offset = 2250;           // all shelter together: the worst cold always bites
    // What was not provided: the exposure runs faster, thousandths more at nothing provided.
    int unprovided_vulnerability = 500;
    // Prices where no market is simulated: the base prices of goods.json. Millionths of a ducat per unit.
    std::int64_t price_grain = 40000, price_wood = 30000, price_cloth = 800000;
    // The AI: what it weighs. Money in thousandths of a ducat.
    std::int64_t ai_man_value = 10;       // a man: the price of a recruit (economy.json: 10 for 1000)
    std::int64_t ai_value_per_development = 500;  // a province held for the months weighed, per development point
    int ai_defence_factor = 3000;         // of the benefit, on one's own soil or in a siege under way
    int ai_wealth_bonus = 1000;           // thousandths more of the benefit for a treasury of a year's income
    // E4.4.1: planning ahead, in peace as at war. Thousandths where not said otherwise.
    int ai_plan_months = 7;              // how far ahead (months): a whole winter, from before it begins
    int prepare_cold_wood_share = 500;   // of a preparation against the cold, what the wood alone gives; the rest is the cloth's
    int ai_plan_lead_months = 2;         // how early it starts preparing (months)
    int ai_prepare_budget_share = 100;   // of the treasury, at most, on one preparation
    int ai_prepare_reserve_months = 3000;  // of the state's expenses it keeps after paying (months)
    int ai_prepare_cooldown_days = 150;  // between two preparations of an army (days)
    int ai_prepare_again_below = 300;    // what is left of a preparation before it renews it
    int ai_late_stock_factor = 2000;     // once the season has begun, it buys only if the stock is this many times the need
    int ai_provision_below_months = 500; // of a month's ration carried: below it, it may buy more
    int ai_site_search_days = 20;        // how far it looks for a province with room (days of march)
    int ai_stay_days = 60;                // how long it reckons to stay at the target
    int ai_horizon_days = 180;
    int ai_reserve_months = 3000;         // thousandths: the treasury must hold this many months of the extra costs
    int ai_slow_share = 700;              // thousandths of the benefit from which it stops forcing marches
};
// Empty when consistent.
[[nodiscard]] const char* check_campaign(const CampaignRules& rules);

// What an army asks for in a month at given conditions.
struct CampaignNeeds {
    std::int64_t wood = 0, cloth = 0, fodder = 0;  // thousandths of a unit
    std::int64_t ration_moved = 0;                 // thousandths of a tonne of grain, for its transport: as a share
    std::int64_t water = 0, lodging = 0;           // money
};
struct CampaignCosts {
    std::int64_t fodder = 0, fuel = 0, clothing = 0, water = 0, logistics = 0, lodging = 0, preparation = 0;  // money, d.c.
    [[nodiscard]] std::int64_t total() const { return fodder + fuel + clothing + water + logistics + lodging + preparation; }
    void add(const CampaignCosts& o) {
        fodder += o.fodder;
        fuel += o.fuel;
        clothing += o.clothing;
        water += o.water;
        logistics += o.logistics;
        lodging += o.lodging;
        preparation += o.preparation;
    }
};
struct CampaignPrices {
    std::int64_t grain = 0, wood = 0, cloth = 0;  // millionths of a ducat per unit
};

// The state of an army in this system.
inline constexpr int kNotPrepared = std::numeric_limits<int>::min();  // serial days before 1970 are negative

struct ArmyCampaign {
    bool quarters = false;
    int quarters_since = 0;
    int prepared_cold = 0, prepared_heat = 0;  // 0..1000
    int prepared_on = kNotPrepared;            // E4.4.1: the last preparation against cold or heat, for the AI's pause
    std::int64_t provisions = 0;               // thousandths of a tonne of grain carried, bought in advance
    int provided = 1000;                       // thousandths of what it needed last month that it got
    // Asked for since the last close of the month.
    std::int64_t wood = 0, cloth = 0, fodder = 0, ration_moved = 0, water = 0, lodging = 0;
    [[nodiscard]] bool idle() const {
        return !quarters && quarters_since == 0 && prepared_cold == 0 && prepared_heat == 0 && prepared_on == kNotPrepared && provisions == 0 && provided == 1000 && wood == 0 && cloth == 0 && fodder == 0 && ration_moved == 0 && water == 0 && lodging == 0;
    }
};

// Thousandths of a full pasture: mild enough, no snow on it, not dried out.
[[nodiscard]] int pasture_permille(const CampaignRules& rules, const ThermalDay& t);
// Thousandths of the men that the province can lodge: 1000 when they fit.
[[nodiscard]] int lodging_permille(const CampaignRules& rules, int men, int development);
// A month's needs. `fodder_men` is the sum over its units of men x their fodder rate (thousandths of a tonne per man).
[[nodiscard]] CampaignNeeds campaign_needs(const CampaignRules& rules, const ClimateExposureRules& exposure, const ThermalDay& t, int harshness_permille, int men, std::int64_t fodder_per_man_milli, bool quarters, int lodged_permille);
// The money of those needs, all provided.
[[nodiscard]] CampaignCosts campaign_costs(const CampaignRules& rules, const CampaignNeeds& needs, const CampaignPrices& prices);

// What comes off the severity (thousandths), never more than max_offset with the shelter of E4.3.
struct CampaignOffsets {
    int cold = 0, heat = 0, vulnerability = 0;
};
[[nodiscard]] CampaignOffsets campaign_offsets(const CampaignRules& rules, const ArmyCampaign& army, bool sheltered, int lodged_permille, const ClimateExposureRules& exposure);

// --- the choice of the AI ------------------------------------------------------------------------
enum class SeasonChoice { Continue, SlowDown, Halt, WinterQuarters, Prepare, Withdraw };
[[nodiscard]] const char* season_choice_name(SeasonChoice c);
struct SeasonOutlook {
    int men = 0;
    int days_to_target = 0;
    std::int64_t expected_loss_ppm = 0;           // of the men, to cold and heat over the campaign, from the model
    std::int64_t expected_loss_prepared_ppm = 0;  // the same, once prepared
    std::int64_t extra_costs_monthly = 0;         // money, at the target's conditions
    std::int64_t prepare_cost = 0;                // money, 0 when it cannot prepare here
    bool prepare_against_heat = false;            // what the campaign would meet: heat rather than cold
    std::int64_t treasury = 0, income_monthly = 0;
    int target_development = 0;
    bool defending = false;                       // its own soil, or a siege of its own under way
    bool has_target = true;
    bool can_quarter = false;                     // lands with supply lines, and it would help here
    bool can_withdraw = false;                    // a milder friendly province in reach
    bool in_danger_here = false;                  // its present conditions cost men if it stays
};
struct SeasonWeighing {
    SeasonChoice choice = SeasonChoice::Continue;
    std::int64_t cost = 0, benefit = 0;  // money
    bool affordable = true;
};
[[nodiscard]] SeasonWeighing weigh_season(const CampaignRules& rules, const SeasonOutlook& outlook);
// Is a state's deficit a reason to give up an army? A season's bill is not, unless the treasury cannot carry it for a few months.
// A month's plan of reinforcements is not one either: the accounts drop it by themselves when the treasury cannot pay.
[[nodiscard]] bool deficit_calls_for_cuts(const CampaignRules& rules, std::int64_t balance, std::int64_t campaign_bill, std::int64_t reinforcement, std::int64_t treasury);

// E4.4.1: what the state can spend on preparing, whatever the preparation is worth.
[[nodiscard]] bool can_spend_on_preparation(const CampaignRules& rules, std::int64_t cost, std::int64_t treasury, std::int64_t expenses_monthly, std::int64_t balance, int loans);
// Are provisions for a march worth what they cost, against the hunger they would spare?
[[nodiscard]] bool provisions_worth_it(const CampaignRules& rules, int men, int attrition_permille, std::int64_t cost);

// E4.4.1: the months ahead for an army that is not going anywhere, from the reference climate.
struct SeasonPlanInput {
    int men = 0;
    bool against_heat = false;
    int months_to_danger = -1;  // -1: nothing ahead in the months looked at; 0: it has begun
    // Of the men, millionths, over those months.
    std::int64_t loss_none = 0, loss_prepared = 0, loss_quarters = 0, loss_both = 0;
    std::int64_t cost_prepare = 0, cost_quarters = 0;  // money over those months; the quarters' net of what they save
    bool can_prepare = false;    // here, with the stock it needs, and not prepared of late
    bool plenty_of_stock = false;  // for a late purchase
    bool can_quarter = false;
    int room = 1000;             // what the province has for it, thousandths of its men
    std::int64_t treasury = 0, expenses_monthly = 0, balance = 0;
    int loans = 0;
};
struct SeasonPlan {
    bool prepare = false, quarters = false;
    bool against_heat = false;
    bool look_for_room = false;   // quarters are worth it, but not in this province
    bool fuel_only = false;       // of a preparation against the cold, the wood alone
    const char* refused = "";     // why it does not prepare: "budget", "too_late", "cooldown_or_stock", "not_worth_it"
    int months_to_danger = -1;
};
[[nodiscard]] SeasonPlan decide_season_plan(const CampaignRules& rules, const SeasonPlanInput& input);

}  // namespace aeternum::sim

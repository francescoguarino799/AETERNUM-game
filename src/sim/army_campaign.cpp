#include "sim/army_campaign.hpp"

#include <algorithm>

namespace aeternum::sim {

namespace {
std::int64_t money_of(std::int64_t quantity_milli, std::int64_t price_micro) {
    return quantity_milli * price_micro / 1000000;
}
}  // namespace

const char* check_campaign(const CampaignRules& r) {
    if (r.fuel_per_1000 < 0 || r.cloth_per_1000 < 0 || r.water_per_1000 < 0 || r.ration_per_1000 < 0 || r.lodging_per_1000 < 0) return "needs must not be negative";
    for (const auto& [unit, q] : r.fodder_per_1000)
        if (q < 0) return "fodder must not be negative";
    if (r.pasture_full_c <= r.pasture_from_c) return "pasture limits out of order";
    if (r.men_per_development <= 0) return "a province must lodge someone";
    if (r.quarters_fuel < 0 || r.quarters_fuel > 1000 || r.quarters_fodder < 0 || r.quarters_fodder > 1000 || r.quarters_transport < 0 || r.quarters_transport > 1000) return "quarters may only reduce those costs";
    if (r.lodging_per_1000 <= 0) return "quarters must have a cost";
    if (r.quarters_recovery < 1000) return "quarters must not slow the recovery";
    if (r.max_offset < 0 || r.max_offset >= 3000) return "max_offset must leave the worst cold something: below 3";
    if (r.prepare_fade_monthly <= 0) return "a preparation must fade";
    if (r.prepare_cold_offset < 0 || r.prepare_heat_offset < 0 || r.unprovided_vulnerability < 0) return "must not be negative";
    if (r.price_grain <= 0 || r.price_wood <= 0 || r.price_cloth <= 0) return "prices must be above zero";
    if (r.ai_man_value < 0 || r.ai_value_per_development < 0 || r.ai_defence_factor < 1000 || r.ai_stay_days < 0 || r.ai_horizon_days <= 0 || r.ai_slow_share < 0 || r.ai_slow_share > 1000) return "AI weights out of range";
    return nullptr;
}

int pasture_permille(const CampaignRules& r, const ThermalDay& t) {
    const std::int64_t warmth = std::clamp<std::int64_t>((static_cast<std::int64_t>(t.mean) - r.pasture_from_c) * 1000 / (r.pasture_full_c - r.pasture_from_c), 0, 1000);
    const std::int64_t open = 1000 - std::clamp(t.snow, 0, 1000);
    const std::int64_t wet = 1000 - std::clamp(t.drought, 0, 1000);
    return static_cast<int>(warmth * open / 1000 * wet / 1000);
}

int lodging_permille(const CampaignRules& r, int men, int development) {
    if (men <= 0) return 1000;
    const std::int64_t capacity = static_cast<std::int64_t>(std::max(0, development)) * r.men_per_development;
    return static_cast<int>(std::min<std::int64_t>(1000, capacity * 1000 / men));
}

CampaignNeeds campaign_needs(const CampaignRules& r, const ClimateExposureRules& x, const ThermalDay& t, int harshness, int men, std::int64_t fodder_per_man_milli, bool quarters, int lodged) {
    CampaignNeeds n;
    const std::int64_t m = std::max(0, men);
    const std::int64_t cold = cold_severity(x, t.low), heat = heat_severity(x, t.high);
    n.wood = r.fuel_per_1000 * cold / 1000 * m / 1000;
    n.cloth = r.cloth_per_1000 * cold / 1000 * m / 1000;
    n.fodder = fodder_per_man_milli * (1000 - pasture_permille(r, t)) / 1000;
    n.water = r.water_per_1000 * heat / 1000 * m / 1000;
    n.ration_moved = r.ration_per_1000 * m / 1000 * std::max(0, harshness - 1000) / 1000;
    if (quarters) {
        // Under a roof, with stores: not free. Crowded, the savings go with the room there is.
        const std::int64_t room = std::clamp(lodged, 0, 1000);
        const auto saved = [&](std::int64_t value, int kept) { return value - (value * (1000 - kept) / 1000) * room / 1000; };
        n.wood = saved(n.wood, r.quarters_fuel);
        n.fodder = saved(n.fodder, r.quarters_fodder);
        n.ration_moved = saved(n.ration_moved, r.quarters_transport);
        // Crowded up to five times over, then no worse: past that the rest lodge as they can.
        const std::int64_t excess = room > 200 ? 1000000 / room - 1000 : 4000;
        n.lodging = r.lodging_per_1000 * m / 1000 * (1000 + excess * r.overcrowding_cost / 1000) / 1000;
    }
    return n;
}

CampaignCosts campaign_costs(const CampaignRules& r, const CampaignNeeds& n, const CampaignPrices& p) {
    CampaignCosts c;
    c.fuel = money_of(n.wood, p.wood);
    c.clothing = money_of(n.cloth, p.cloth);
    c.fodder = money_of(n.fodder, p.grain);
    c.water = n.water;
    c.logistics = money_of(n.ration_moved, p.grain) * r.transport_share / 1000;
    c.lodging = n.lodging;
    return c;
}

CampaignOffsets campaign_offsets(const CampaignRules& r, const ArmyCampaign& a, bool sheltered, int lodged, const ClimateExposureRules& x) {
    CampaignOffsets o;
    const int room = a.quarters ? std::clamp(lodged, 0, 1000) : 0;
    o.cold = r.quarters_shelter_cold * room / 1000 + r.prepare_cold_offset * std::clamp(a.prepared_cold, 0, 1000) / 1000;
    o.heat = r.quarters_shelter_heat * room / 1000 + r.prepare_heat_offset * std::clamp(a.prepared_heat, 0, 1000) / 1000;
    // Everything together stays within the ceiling, the shelter of E4.3 included.
    o.cold = std::min(o.cold, std::max(0, r.max_offset - (sheltered ? x.shelter_cold : 0)));
    o.heat = std::min(o.heat, std::max(0, r.max_offset - (sheltered ? x.shelter_heat : 0)));
    o.vulnerability = r.unprovided_vulnerability * (1000 - std::clamp(a.provided, 0, 1000)) / 1000;
    return o;
}

bool deficit_calls_for_cuts(const CampaignRules& r, std::int64_t balance, std::int64_t campaign_bill, std::int64_t reinforcement, std::int64_t treasury) {
    const std::int64_t without_plan = balance + reinforcement;
    if (without_plan + campaign_bill < 0) return true;
    return without_plan < 0 && treasury * 1000 < -without_plan * r.ai_reserve_months;
}

bool can_spend_on_preparation(const CampaignRules& r, std::int64_t cost, std::int64_t treasury, std::int64_t expenses_monthly, std::int64_t balance, int loans) {
    if (cost <= 0) return false;
    if (loans > 0 || balance < 0) return false;
    if (cost * 1000 > treasury * r.ai_prepare_budget_share) return false;
    return (treasury - cost) * 1000 >= expenses_monthly * r.ai_prepare_reserve_months;
}

bool provisions_worth_it(const CampaignRules& r, int men, int attrition_permille, std::int64_t cost) {
    const std::int64_t spared = static_cast<std::int64_t>(std::max(0, men)) * std::max(0, attrition_permille) / 1000 * r.prepare_provisions_months / 1000;
    return spared * r.ai_man_value >= cost;
}

SeasonPlan decide_season_plan(const CampaignRules& r, const SeasonPlanInput& in) {
    SeasonPlan plan;
    plan.against_heat = in.against_heat;
    plan.months_to_danger = in.months_to_danger;
    if (in.months_to_danger < 0 || in.loss_none <= 0) {
        plan.months_to_danger = -1;
        return plan;
    }
    const auto value = [&](std::int64_t loss) { return static_cast<std::int64_t>(in.men) * loss / 1000000 * r.ai_man_value; };
    const std::int64_t none = value(in.loss_none);
    const bool in_time = in.months_to_danger <= r.ai_plan_lead_months && (in.months_to_danger > 0 || in.plenty_of_stock);
    const bool budget = can_spend_on_preparation(r, in.cost_prepare, in.treasury, in.expenses_monthly, in.balance, in.loans);
    const bool may_prepare = in.can_prepare && in_time && budget;
    const bool quarters_now = in.can_quarter && in.months_to_danger <= 1 && in.treasury * 1000 >= in.cost_quarters * r.ai_prepare_reserve_months / std::max(1, r.ai_plan_months);
    const std::int64_t with_prepare = value(in.loss_prepared) + in.cost_prepare;
    const std::int64_t with_quarters = value(in.loss_quarters) + in.cost_quarters;
    const std::int64_t with_both = value(in.loss_both) + in.cost_prepare + in.cost_quarters;
    std::int64_t best = none;
    if (may_prepare && with_prepare < best) {
        best = with_prepare;
        plan.prepare = true;
    }
    if (quarters_now && with_quarters < best) {
        best = with_quarters;
        plan.prepare = false;
        plan.quarters = true;
    }
    if (may_prepare && quarters_now && with_both < best) {
        plan.prepare = plan.quarters = true;
    }
    if (plan.quarters && in.room < 500) plan.look_for_room = true;
    if (!plan.prepare && with_prepare < none) {
        plan.refused = !in.can_prepare ? "cooldown_or_stock" : !in_time ? "too_late" : !budget ? "budget" : "not_worth_it";
    } else if (!plan.prepare) {
        plan.refused = "not_worth_it";
    }
    return plan;
}

const char* season_choice_name(SeasonChoice c) {
    switch (c) {
        case SeasonChoice::Continue: return "continue";
        case SeasonChoice::SlowDown: return "slow_down";
        case SeasonChoice::Halt: return "halt";
        case SeasonChoice::WinterQuarters: return "winter_quarters";
        case SeasonChoice::Prepare: return "prepare";
        case SeasonChoice::Withdraw: return "withdraw";
    }
    return "?";
}

SeasonWeighing weigh_season(const CampaignRules& r, const SeasonOutlook& o) {
    SeasonWeighing w;
    const std::int64_t days = static_cast<std::int64_t>(o.days_to_target) + r.ai_stay_days;
    const std::int64_t extra = o.extra_costs_monthly * std::min<std::int64_t>(days, r.ai_horizon_days) / 30;
    const auto cost_at = [&](std::int64_t loss_ppm) { return static_cast<std::int64_t>(o.men) * loss_ppm / 1000000 * r.ai_man_value + extra; };
    w.cost = cost_at(o.expected_loss_ppm);
    // What it would win: a richer state can carry a dearer campaign. No state is favoured by its name or its place.
    std::int64_t benefit = o.has_target ? static_cast<std::int64_t>(std::max(1, o.target_development)) * r.ai_value_per_development : 0;
    if (o.defending) benefit = benefit * r.ai_defence_factor / 1000;
    const std::int64_t year = std::max<std::int64_t>(1, o.income_monthly * 12);
    const std::int64_t wealth = std::clamp<std::int64_t>(o.treasury * 1000 / year, 0, 1000);
    benefit = benefit * (1000 + wealth * r.ai_wealth_bonus / 1000) / 1000;
    w.benefit = benefit;
    w.affordable = o.treasury * 1000 >= o.extra_costs_monthly * r.ai_reserve_months;
    const bool worth_it = w.cost <= w.benefit && (w.affordable || o.defending);
    // A preparation it can pay for, and that spares more than it costs: first that, whether or not the campaign is worth it as it stands.
    const bool prepare_pays = o.prepare_cost > 0 && o.treasury >= o.prepare_cost * 2 && w.affordable && o.expected_loss_prepared_ppm < o.expected_loss_ppm;
    if (worth_it) {
        if (prepare_pays && cost_at(o.expected_loss_prepared_ppm) + o.prepare_cost < w.cost) {
            w.choice = SeasonChoice::Prepare;
            return w;
        }
        w.choice = w.cost * 1000 >= w.benefit * r.ai_slow_share && o.expected_loss_ppm > 0 ? SeasonChoice::SlowDown : SeasonChoice::Continue;
        return w;
    }
    // Not worth it as it stands. Would a preparation it can pay for make it so?
    if (prepare_pays && cost_at(o.expected_loss_prepared_ppm) + o.prepare_cost <= w.benefit) {
        w.choice = SeasonChoice::Prepare;
        return w;
    }
    if (o.can_quarter && o.in_danger_here) w.choice = SeasonChoice::WinterQuarters;
    else if (o.can_withdraw && o.in_danger_here) w.choice = SeasonChoice::Withdraw;
    else w.choice = SeasonChoice::Halt;
    return w;
}

}  // namespace aeternum::sim

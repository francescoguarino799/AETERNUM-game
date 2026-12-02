#pragma once
// The "Economia" tab of the state card (docs/economy.md): the accounts of the
// state from the simulation, item by item, and, for the state the player
// governs, the economic actions with their requirements, recruitment included
// (docs/military.md). Pure logic.

#include <string>

#include "game/state_card.hpp"
#include "sim/diplomacy.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/merchants.hpp"
#include "sim/policy.hpp"
#include "sim/trade.hpp"
#include "sim/military.hpp"

namespace aeternum::game {

// Phase 2.12: whether the builder below adds its tab (its only condition), for the titles of the tabs without the tab
// (the bar: Application::player_view).
[[nodiscard]] bool has_economy_tab(const StateCard& card, const sim::GameState& state);
[[nodiscard]] inline bool has_war_tab(const StateCard& card) { return card.is_state; }

// Inserts the tab after "Governo". `player` is the tag the player governs ("" =
// observer: no actions); `province` is the selected province (investment, recruitment).
void add_economy_tab(StateCard& card, const sim::GameState& state, const sim::EconomyRules& rules, const std::string& player,
                     const std::string& province, const sim::MilitaryRules* military = nullptr, const sim::GoodsRules* goods = nullptr,
                     const sim::MerchantRules* merchants = nullptr, const sim::TradeRules* trade = nullptr,
                     const sim::TradeRoutes* routes = nullptr);  // phase 2.11: the routes as they are now (none: each check computes them)

// The rules the market actions need (docs/merchants.md): "company", "lend:<merchant>:<amount>",
// "contract:<market>:<good>", "cancel_contract:<id>".
struct MarketRules {
    const sim::GoodsRules* goods = nullptr;
    const sim::TradeRules* trade = nullptr;
    const sim::MerchantRules* merchants = nullptr;
    const sim::PolicyRules* policy = nullptr;  // the "Commercio" tab's actions (game/trade_policy_card.hpp)
};

// The "Guerra" tab: the wars and occupations of the state; for another state than the
// player's, "Dichiara guerra" or "Pace bianca" (docs/military.md).
// With `diplomacy` (docs/diplomacy.md) each war shows its score and length, and peace is
// a proposal the other state accepts or refuses by its rule.
// E4.5: with `graph` and the selected `province`, what game/war_card.hpp adds.
void add_war_tab(StateCard& card, const sim::GameState& state, const sim::MilitaryRules& military, const std::string& player,
                 const sim::DiplomacyRules* diplomacy = nullptr, const sim::MovementGraph* graph = nullptr, const std::string& province = {});

// Runs an action of the tab on the simulation; the text says what happened or why not.
// `military` is needed by "recruit:<province>" (the speed of the new army).
// With `diplomacy`: "war:" has its consequences (stability, opinion, defensive allies),
// "peace:" asks the other state, and "ally:", "unally:", "gift:" exist (docs/diplomacy.md).
sim::ActionResult run_card_action(sim::GameState& state, const sim::EconomyRules& rules, const std::string& player, const std::string& id,
                                  const sim::MilitaryRules* military = nullptr, const sim::DiplomacyRules* diplomacy = nullptr,
                                  const sim::MovementGraph* graph = nullptr, const MarketRules* markets = nullptr);

}  // namespace aeternum::game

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

// Inserts the tab after "Governo". `player` is the tag the player governs ("" =
// observer: no actions); `province` is the selected province (investment, recruitment).
void add_economy_tab(StateCard& card, const sim::GameState& state, const sim::EconomyRules& rules, const std::string& player,
                     const std::string& province, const sim::MilitaryRules* military = nullptr, const sim::GoodsRules* goods = nullptr,
                     const sim::MerchantRules* merchants = nullptr, const sim::TradeRules* trade = nullptr);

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
void add_war_tab(StateCard& card, const sim::GameState& state, const sim::MilitaryRules& military, const std::string& player,
                 const sim::DiplomacyRules* diplomacy = nullptr);

// Runs an action of the tab on the simulation; the text says what happened or why not.
// `military` is needed by "recruit:<province>" (the speed of the new army).
// With `diplomacy`: "war:" has its consequences (stability, opinion, defensive allies),
// "peace:" asks the other state, and "ally:", "unally:", "gift:" exist (docs/diplomacy.md).
sim::ActionResult run_card_action(sim::GameState& state, const sim::EconomyRules& rules, const std::string& player, const std::string& id,
                                  const sim::MilitaryRules* military = nullptr, const sim::DiplomacyRules* diplomacy = nullptr,
                                  const sim::MovementGraph* graph = nullptr, const MarketRules* markets = nullptr);

}  // namespace aeternum::game

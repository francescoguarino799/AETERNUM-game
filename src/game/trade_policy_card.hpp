#pragma once
// The "Commercio" tab of a state's card (docs/trade_policy.md): its duties and what they
// collected, its trade treaties, concessions and embargoes, its main imports and exports,
// from the simulation. For the player's state, the actions on duties and concessions; on
// another state's card, the trade treaties with it.

#include <string>

#include "game/state_card.hpp"
#include "sim/goods.hpp"
#include "sim/policy.hpp"
#include "sim/simulation.hpp"

namespace aeternum::game {

// Phase 2.12: whether the builder below adds its tab (its only condition), for the titles of the tabs without the tab
// (the bar: Application::player_view).
[[nodiscard]] bool has_trade_policy_tab(const StateCard& card, const sim::GameState& state);
void add_trade_policy_tab(StateCard& card, const sim::GameState& state, const sim::PolicyRules& rules, const sim::GoodsRules* goods, const std::string& player,
                          const std::string& province);

// "tariff:<import|export>:<permille>", "concession:<merchant>:<market>:<good>",
// "revoke_concession:<id>", "trade_treaty:<kind>:<months>:<tag>", "end_trade_treaty:<tag>".
// Returns false in `handled` for an id that is not one of these.
sim::ActionResult run_trade_policy_action(sim::GameState& state, const sim::PolicyRules& rules, const std::string& player, const std::string& id, bool& handled);

}  // namespace aeternum::game

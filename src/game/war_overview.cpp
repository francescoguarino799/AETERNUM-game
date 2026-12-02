#include "game/war_overview.hpp"

#include "sim/war_peace.hpp"

namespace aeternum::game {

std::vector<WarFront> war_fronts(const sim::GameState& state, const sim::MilitaryRules& rules, const std::string& player) {
    std::vector<WarFront> out;
    if (player.empty()) return out;
    const auto name = [&](const std::string& tag) {
        const world::Nation* n = state.campaign.nation(tag);
        return n != nullptr ? n->name : tag;
    };
    for (const std::string& enemy : sim::enemies_of(state, player)) {
        WarFront f;
        f.enemy = enemy;
        f.enemy_name = name(enemy);
        if (const sim::WarRecord* w = sim::war_record(state, player, enemy)) {
            const bool a_is_us = w->a == player;
            f.recorded = true;
            f.declared_known = w->goal != "unstated";
            f.we_began = f.declared_known && a_is_us;
            f.goal = sim::war_goal_name(w->goal);
            if (!w->provinces.empty() || !w->for_state.empty()) f.goal_progress = sim::goal_progress(state, *w);
            if (!w->for_state.empty()) f.for_state_name = name(w->for_state);
            f.start = f.declared_known ? w->start : 0;
            f.our_battles = a_is_us ? w->battles_a : w->battles_b;
            f.their_battles = a_is_us ? w->battles_b : w->battles_a;
            f.our_losses = a_is_us ? w->losses_a : w->losses_b;
            f.their_losses = a_is_us ? w->losses_b : w->losses_a;
        }
        f.score = sim::negotiating_score(state, rules, player, enemy).total;
        for (const auto& [id, p] : state.campaign.provinces) {
            if (p.owner == enemy && p.controller == player) ++f.we_occupy;
            if (p.owner == player && p.controller == enemy) ++f.they_occupy;
        }
        for (const auto& [province, o] : state.occupations) {
            if (!o.fortified) continue;
            const world::ProvinceState* p = state.campaign.state(province);
            const std::string holder = p == nullptr ? std::string() : (p->controller.empty() ? p->owner : p->controller);
            if (o.tag == player && holder == enemy) ++f.our_sieges;
            if (o.tag == enemy && holder == player) ++f.their_sieges;
        }
        out.push_back(std::move(f));
    }
    return out;
}

}  // namespace aeternum::game

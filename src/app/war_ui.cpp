// Battles and sieges on the map and in their panels (docs/military.md, "Battaglie e
// assedi sulla mappa"): a marker for every battle and siege in view, a click opens
// its panel. The full scenes of the nearest ones (the two lines facing each other,
// the camp and the engines around a city) are drawn with the armies in
// miniature_ui.cpp. Everything is read from the simulation (game/war_scene.hpp,
// sim::siege_view); nothing here writes it.

#include <algorithm>
#include <cmath>
#include <numbers>

#include "app/application.hpp"
#include "app/style.hpp"

namespace aeternum::app {

namespace {

constexpr float kTau = 2 * std::numbers::pi_v<float>;
constexpr render::Rgba kInkDark{24, 20, 16, 235};

render::Rgba nation_rgba(const world::Campaign* c, const std::string& tag) {
    const world::Nation* n = c ? c->nation(tag) : nullptr;
    return n ? render::Rgba{n->color[0], n->color[1], n->color[2], 255} : render::Rgba{120, 120, 120, 255};
}

render::Rgba with_alpha(render::Rgba c, float a) {
    c.a = static_cast<std::uint8_t>(std::clamp(static_cast<float>(c.a) * a, 0.0f, 255.0f));
    return c;
}

bool inside(const game::ScreenBox& b, float x, float y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }

}  // namespace

std::optional<geo::Vec2> Application::province_on_screen(const std::string& province, float near_x) const {
    if (!movement_graph_ || !camera_) return std::nullopt;
    const int v = movement_graph_->index(province);
    if (v < 0) return std::nullopt;
    geo::Vec2 p = to_screen(movement_graph_->point(v));
    const double world_px = camera_->world_width() * camera_->pixels_per_unit();
    if (world_px > 0) {
        while (p.x - near_x > world_px / 2) p.x -= world_px;
        while (near_x - p.x > world_px / 2) p.x += world_px;
    }
    return p;
}

void Application::track_battles() {
    if (!sim_ || !military_rules_) return;
    const sim::GameState& st = sim_->state();
    const std::uint64_t now = SDL_GetTicks();
    // A battle seen last frame and gone now has ended: its field stays a few seconds, fading.
    for (const auto& [id, view] : battles_seen_)
        if (!st.battles.count(id)) aftermath_[id] = {game::battle_winner(st, view.province), view, now};
    battles_seen_.clear();
    for (game::BattleView& v : game::battle_views(st, *military_rules_)) battles_seen_.emplace(v.id, std::move(v));
    constexpr std::uint64_t kAftermathMs = 6000;
    for (auto it = aftermath_.begin(); it != aftermath_.end();) it = now - it->second.ended_ms > kAftermathMs ? aftermath_.erase(it) : std::next(it);
    if (selected_battle_ != 0 && !st.battles.count(selected_battle_) && !aftermath_.count(selected_battle_)) selected_battle_ = 0;
}

void Application::draw_war_markers() {
    war_boxes_.clear();
    if (!sim_ || !military_rules_ || !movement_graph_ || !camera_) return;
    const sim::GameState& st = sim_->state();
    const float ps = pixel_scale_;
    const float w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    const float time = static_cast<float>(SDL_GetTicks()) / 1000.0f;
    auto visible = [&](float x, float y) { return x > -30 && x < w + 30 && y > hud_.top_bar.y1 && y < h + 30; };
    auto disc = [&](float cx, float cy, float r, render::Rgba c) {
        constexpr int n = 20;
        for (int k = 0; k < n; ++k) {
            const float a0 = kTau * static_cast<float>(k) / n, a1 = kTau * static_cast<float>(k + 1) / n;
            renderer_->overlay_triangle(cx, cy, cx + r * std::cos(a0), cy + r * std::sin(a0), cx + r * std::cos(a1), cy + r * std::sin(a1), c);
        }
    };
    // An arc from the top, clockwise, over `share` of the circle.
    auto arc = [&](float cx, float cy, float r, float from, float share, float width, render::Rgba c) {
        const int n = std::max(2, static_cast<int>(28 * share));
        for (int k = 0; k < n; ++k) {
            const float a0 = from + kTau * share * static_cast<float>(k) / static_cast<float>(n);
            const float a1 = from + kTau * share * static_cast<float>(k + 1) / static_cast<float>(n);
            renderer_->overlay_line(cx + r * std::cos(a0), cy + r * std::sin(a0), cx + r * std::cos(a1), cy + r * std::sin(a1), width, c);
        }
    };
    const float r = 9.0f * ps;
    auto anchor = [&](const std::string& key, const std::string& province) -> std::optional<geo::Vec2> {
        if (const auto a = war_anchor_.find(key); a != war_anchor_.end()) return a->second;
        auto p = province_on_screen(province, w * 0.5f);
        if (p) p->y -= 30.0f * ps;  // above the armies' standards
        return p;
    };

    // Sieges: a tower in a ring that fills with the progress, in the besieger's colour.
    for (const auto& [province, o] : st.occupations) {
        if (!o.fortified) continue;
        const auto view = sim::siege_view(st, *military_rules_, province);
        const std::string key = "siege:" + province;
        const auto at = anchor(key, province);
        if (!view || !at || !visible(static_cast<float>(at->x), static_cast<float>(at->y))) continue;
        const float x = static_cast<float>(at->x), y = static_cast<float>(at->y);
        const bool idle = view->phase == sim::SiegePhase::Stalled || view->phase == sim::SiegePhase::Suspended;
        const render::Rgba besieger = nation_rgba(campaign_, view->besieger);
        disc(x, y, r + 3.0f * ps, kInkDark);
        arc(x, y, r + 0.5f * ps, -kTau / 4, 1.0f, 2.5f * ps, render::Rgba{70, 62, 50, 255});
        arc(x, y, r + 0.5f * ps, -kTau / 4, std::clamp(static_cast<float>(view->progress) / 1000.0f, 0.0f, 1.0f), 2.8f * ps,
            idle ? with_alpha(besieger, 0.5f) : besieger);
        // The tower: walls in the holder's colour, merlons, a dark gate.
        const render::Rgba holder = nation_rgba(campaign_, view->holder);
        const float tw = 8.0f * ps, th = 8.0f * ps;
        renderer_->overlay_rect(x - tw * 0.5f, y - th * 0.4f, tw, th, style::kParchment);
        for (int k = 0; k < 3; ++k) renderer_->overlay_rect(x - tw * 0.5f + static_cast<float>(k) * tw * 0.4f, y - th * 0.4f - 2.0f * ps, tw * 0.2f, 2.0f * ps, style::kParchment);
        renderer_->overlay_rect(x - 1.5f * ps, y + th * 0.6f - 4.0f * ps, 3.0f * ps, 4.0f * ps, kInkDark);
        renderer_->overlay_rect(x - tw * 0.5f, y + th * 0.6f - 1.2f * ps, tw, 1.2f * ps, holder);
        if (selected_siege_ == province) arc(x, y, r + 4.5f * ps, 0, 1.0f, 1.5f * ps, style::kGoldBright);
        war_boxes_.push_back({{x - r - 4 * ps, y - r - 4 * ps, x + r + 4 * ps, y + r + 4 * ps}, key});
    }

    // Battles: crossed swords on a disc ringed with the two sides' colours, the balance of
    // their morale underneath. A battle just ended fades, with the winner's colour.
    auto battle_marker = [&](const game::BattleView& b, const std::string& key, float fade, const std::string& winner) {
        const auto at = anchor(key, b.province);
        if (!at || !visible(static_cast<float>(at->x), static_cast<float>(at->y))) return;
        const float x = static_cast<float>(at->x), y = static_cast<float>(at->y);
        const render::Rgba att = nation_rgba(campaign_, b.attacker.tag), def = nation_rgba(campaign_, b.defender.tag);
        const float pulse = fade < 1.0f ? 0.0f : 0.6f * ps * (0.5f + 0.5f * std::sin(time * 3.0f));
        disc(x, y, r + 3.0f * ps + pulse, with_alpha(kInkDark, fade));
        arc(x, y, r + 1.0f * ps + pulse, kTau / 4, 0.5f, 2.5f * ps, with_alpha(att, fade));  // left half: the side that came
        arc(x, y, r + 1.0f * ps + pulse, -kTau / 4, 0.5f, 2.5f * ps, with_alpha(def, fade));  // right half: the side that held
        const render::Rgba blade = with_alpha(fade < 1.0f && !winner.empty() ? nation_rgba(campaign_, winner) : style::kText, fade);
        const float s = 6.0f * ps;
        renderer_->overlay_line(x - s, y + s, x + s, y - s, 2.0f * ps, blade);
        renderer_->overlay_line(x + s, y + s, x - s, y - s, 2.0f * ps, blade);
        renderer_->overlay_line(x - s + 1.0f * ps, y + s - 4.0f * ps, x - s + 4.0f * ps, y + s - 1.0f * ps, 2.0f * ps, with_alpha(style::kGold, fade));  // hilts
        renderer_->overlay_line(x + s - 1.0f * ps, y + s - 4.0f * ps, x + s - 4.0f * ps, y + s - 1.0f * ps, 2.0f * ps, with_alpha(style::kGold, fade));
        if (fade >= 1.0f) {
            // Morale left on each side, as a share of the bar.
            const float bw = 30.0f * ps, bh = 4.0f * ps, bx = x - bw * 0.5f, by = y + r + 5.0f * ps;
            const float total = static_cast<float>(std::max(1, b.attacker.morale_permille + b.defender.morale_permille));
            const float left = bw * static_cast<float>(b.attacker.morale_permille) / total;
            renderer_->overlay_rect(bx - ps, by - ps, bw + 2 * ps, bh + 2 * ps, kInkDark);
            renderer_->overlay_rect(bx, by, left, bh, att);
            renderer_->overlay_rect(bx + left, by, bw - left, bh, def);
        }
        if (selected_battle_ == b.id) arc(x, y, r + 5.5f * ps, 0, 1.0f, 1.5f * ps, with_alpha(style::kGoldBright, fade));
        war_boxes_.push_back({{x - r - 4 * ps, y - r - 4 * ps, x + r + 4 * ps, y + r + 12 * ps}, key});
    };
    const std::uint64_t now = SDL_GetTicks();
    for (const auto& [id, a] : aftermath_) {
        const float fade = std::clamp(1.0f - static_cast<float>(now - a.ended_ms) / 6000.0f, 0.0f, 0.95f);
        battle_marker(a.last, "battle:" + std::to_string(id), fade, a.winner);
    }
    for (const auto& [id, b] : battles_seen_) battle_marker(b, "battle:" + std::to_string(id), 1.0f, {});
}

bool Application::war_click(float window_x, float window_y) {
    const float x = window_x * pixel_scale_, y = window_y * pixel_scale_;
    for (auto it = war_boxes_.rbegin(); it != war_boxes_.rend(); ++it) {
        if (!inside(it->first, x, y)) continue;
        const std::string& key = it->second;
        if (key.rfind("battle:", 0) == 0) {
            selected_battle_ = std::stoull(key.substr(7));
            selected_siege_.clear();
        } else {
            selected_siege_ = key.substr(6);
            selected_battle_ = 0;
        }
        return true;
    }
    return false;
}

}  // namespace aeternum::app

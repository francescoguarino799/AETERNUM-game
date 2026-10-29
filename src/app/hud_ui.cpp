// The strategic interface around the map (docs/interface.md): top bar with the
// governed state's indicators and the time, left bar with the state's panels,
// minimap with the view, tooltips. What the numbers say comes from
// game::strategic_indicators; this file only lays it out and routes clicks.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "app/application.hpp"
#include "app/style.hpp"
#include "render/offscreen.hpp"
#include "sim/date.hpp"

namespace aeternum::app {

using namespace style;

namespace {

bool inside(const game::ScreenBox& b, float x, float y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }

}  // namespace

// --- drawing helpers -----------------------------------------------------------------------

void Application::draw_ornate_frame(const game::ScreenBox& b, render::Rgba fill, float s) {
    const float w = b.x1 - b.x0, h = b.y1 - b.y0;
    renderer_->overlay_rect(b.x0 - 2 * s, b.y0 - 2 * s, w + 4 * s, h + 4 * s, render::Rgba{10, 8, 6, 200});  // soft edge
    renderer_->overlay_rect(b.x0, b.y0, w, h, fill);
    // Double gold rule: the outer one bright, the inner one dim.
    const float t = 1.2f * s, i = 4.0f * s;
    renderer_->overlay_rect(b.x0, b.y0, w, t, kGold);
    renderer_->overlay_rect(b.x0, b.y1 - t, w, t, kGold);
    renderer_->overlay_rect(b.x0, b.y0, t, h, kGold);
    renderer_->overlay_rect(b.x1 - t, b.y0, t, h, kGold);
    renderer_->overlay_rect(b.x0 + i, b.y0 + i, w - 2 * i, 0.8f * s, kGoldDim);
    renderer_->overlay_rect(b.x0 + i, b.y1 - i, w - 2 * i, 0.8f * s, kGoldDim);
    renderer_->overlay_rect(b.x0 + i, b.y0 + i, 0.8f * s, h - 2 * i, kGoldDim);
    renderer_->overlay_rect(b.x1 - i, b.y0 + i, 0.8f * s, h - 2 * i, kGoldDim);
    // Corners: a small lozenge of gold with a wine heart.
    const float r = 5.5f * s;
    for (const auto& [cx, cy] : {std::pair{b.x0, b.y0}, std::pair{b.x1, b.y0}, std::pair{b.x0, b.y1}, std::pair{b.x1, b.y1}}) {
        renderer_->overlay_triangle(cx - r, cy, cx, cy - r, cx + r, cy, kGold);
        renderer_->overlay_triangle(cx - r, cy, cx, cy + r, cx + r, cy, kGold);
        renderer_->overlay_triangle(cx - r * 0.45f, cy, cx, cy - r * 0.45f, cx + r * 0.45f, cy, kWine);
        renderer_->overlay_triangle(cx - r * 0.45f, cy, cx, cy + r * 0.45f, cx + r * 0.45f, cy, kWine);
    }
}

namespace {

// Filled disc and ring from triangles and segments (the overlay has no circles).
void disc(render::MapRenderer& r, float cx, float cy, float radius, render::Rgba c, int n = 24) {
    for (int k = 0; k < n; ++k) {
        const float a0 = static_cast<float>(k) / static_cast<float>(n) * 2 * std::numbers::pi_v<float>;
        const float a1 = static_cast<float>(k + 1) / static_cast<float>(n) * 2 * std::numbers::pi_v<float>;
        r.overlay_triangle(cx, cy, cx + radius * std::cos(a0), cy + radius * std::sin(a0), cx + radius * std::cos(a1), cy + radius * std::sin(a1), c);
    }
}

void ring(render::MapRenderer& r, float cx, float cy, float radius, float width, render::Rgba c, int n = 40) {
    for (int k = 0; k < n; ++k) {
        const float a0 = static_cast<float>(k) / static_cast<float>(n) * 2 * std::numbers::pi_v<float>;
        const float a1 = static_cast<float>(k + 1) / static_cast<float>(n) * 2 * std::numbers::pi_v<float>;
        r.overlay_line(cx + radius * std::cos(a0), cy + radius * std::sin(a0), cx + radius * std::cos(a1), cy + radius * std::sin(a1), width, c);
    }
}

}  // namespace

// Icons drawn with the overlay's shapes, in one colour: they keep the style of
// the engraved compass and of the map's ornaments, at any size.
void Application::draw_hud_icon(HudIcon icon, float cx, float cy, float size, render::Rgba c) {
    render::MapRenderer& r = *renderer_;
    const float u = size / 20.0f;  // the icons are designed on a 20-unit square
    auto X = [&](float v) { return cx + v * u; };
    auto Y = [&](float v) { return cy + v * u; };
    auto line = [&](float x0, float y0, float x1, float y1, float wdt) { r.overlay_line(X(x0), Y(y0), X(x1), Y(y1), wdt * u, c); };
    auto rect = [&](float x0, float y0, float x1, float y1) { r.overlay_rect(X(x0), Y(y0), (x1 - x0) * u, (y1 - y0) * u, c); };
    auto tri = [&](float x0, float y0, float x1, float y1, float x2, float y2) { r.overlay_triangle(X(x0), Y(y0), X(x1), Y(y1), X(x2), Y(y2), c); };
    const render::Rgba hole{20, 16, 11, 255};
    switch (icon) {
        case HudIcon::Coin:  // two stacked coins
            disc(r, X(-2.5f), Y(2.5f), 6.5f * u, c);
            ring(r, X(-2.5f), Y(2.5f), 4.6f * u, 1.0f * u, hole, 20);
            disc(r, X(3), Y(-2.5f), 6.5f * u, c);
            ring(r, X(3), Y(-2.5f), 6.5f * u, 1.2f * u, hole, 24);
            ring(r, X(3), Y(-2.5f), 4.3f * u, 1.0f * u, hole, 20);
            break;
        case HudIcon::Scales:  // stability: a balance
            rect(-0.9f, -8, 0.9f, 7);
            rect(-5, 7, 5, 9);
            line(-8, -5, 8, -5, 1.6f);
            tri(-8, -5, -11, 2, -5, 2);
            tri(8, -5, 5, 2, 11, 2);
            disc(r, X(0), Y(-8.5f), 1.8f * u, c, 12);
            break;
        case HudIcon::Debt:  // a scroll with a seal
            rect(-8, -6, 6, 5);
            disc(r, X(-8), Y(-0.5f), 5.5f * u * 0.5f, c, 12);
            disc(r, X(6), Y(-0.5f), 5.5f * u * 0.5f, c, 12);
            line(-5, -2.5f, 3, -2.5f, 1.0f);
            line(-5, 0.5f, 3, 0.5f, 1.0f);
            disc(r, X(4), Y(6), 3.4f * u, kBad, 14);
            break;
        case HudIcon::Banner:  // provinces: a banner on its pole
            rect(-7, -9, -5.4f, 9);
            rect(-5.4f, -8, 8, 0);
            tri(8, -8, 8, 0, 4.5f, -4);
            r.overlay_triangle(X(8.2f), Y(-8), X(8.2f), Y(0), X(4.6f), Y(-4), hole);
            disc(r, X(-6.2f), Y(-9.5f), 1.6f * u, c, 10);
            break;
        case HudIcon::Swords:
        case HudIcon::War: {  // two crossed swords
            line(-8, 8, 7, -7, 2.0f);
            line(8, 8, -7, -7, 2.0f);
            line(-8.5f, 3.5f, -3.5f, 8.5f, 1.8f);
            line(8.5f, 3.5f, 3.5f, 8.5f, 1.8f);
            tri(7, -7, 9, -9, 8.5f, -6);
            tri(-7, -7, -9, -9, -8.5f, -6);
            if (icon == HudIcon::War) disc(r, X(0), Y(0), 3.2f * u, kBad, 14);
            break;
        }
        case HudIcon::Crown:
            rect(-8, 2, 8, 6);
            tri(-8, 2, -8, -6, -3, 2);
            tri(-4, 2, 0, -8, 4, 2);
            tri(3, 2, 8, -6, 8, 2);
            for (const float x : {-8.0f, 0.0f, 8.0f}) disc(r, X(x), Y(x == 0 ? -8.5f : -6.5f), 1.6f * u, c, 10);
            rect(-8, 7, 8, 8.5f);
            break;
        case HudIcon::People:  // society: three figures
            for (const auto& [x, y, k] : {std::tuple{-6.0f, -2.0f, 0.8f}, std::tuple{6.0f, -2.0f, 0.8f}, std::tuple{0.0f, -4.0f, 1.0f}}) {
                disc(r, X(x), Y(y), 3.0f * u * k, c, 14);
                tri(x - 5 * k, y + 12 * k, x + 5 * k, y + 12 * k, x, y + 2.5f * k);
                rect(x - 5 * k, y + 8 * k, x + 5 * k, y + 12 * k);
            }
            break;
        case HudIcon::Seal:  // diplomacy: a treaty with its seal
            rect(-7, -9, 7, 6);
            r.overlay_rect(X(-4.5f), Y(-6), 9 * u, 0.9f * u, hole);
            r.overlay_rect(X(-4.5f), Y(-3.5f), 9 * u, 0.9f * u, hole);
            r.overlay_rect(X(-4.5f), Y(-1), 6 * u, 0.9f * u, hole);
            disc(r, X(3.5f), Y(5.5f), 4.0f * u, kWine, 16);
            ring(r, X(3.5f), Y(5.5f), 4.0f * u, 1.0f * u, c, 16);
            tri(1.5f, 8.5f, 0, 11, 3, 9.5f);
            break;
        case HudIcon::Book:  // the journal: an open book
            tri(-9, -6, -1, -4, -9, 7);
            tri(-1, -4, -1, 9, -9, 7);
            tri(9, -6, 1, -4, 9, 7);
            tri(1, -4, 1, 9, 9, 7);
            break;
        case HudIcon::Gear: {
            disc(r, cx, cy, 6.5f * u, c, 24);
            for (int k = 0; k < 8; ++k) {
                const float a = static_cast<float>(k) * std::numbers::pi_v<float> / 4;
                const float ca = std::cos(a), sa = std::sin(a);
                auto p = [&](float along, float across) { return std::pair{cx + (along * ca - across * sa) * u, cy + (along * sa + across * ca) * u}; };
                const auto [x0, y0] = p(5, -2);
                const auto [x1, y1] = p(9.5f, -1.6f);
                const auto [x2, y2] = p(9.5f, 1.6f);
                const auto [x3, y3] = p(5, 2);
                r.overlay_triangle(x0, y0, x1, y1, x2, y2, c);
                r.overlay_triangle(x0, y0, x2, y2, x3, y3, c);
            }
            disc(r, cx, cy, 2.8f * u, hole, 14);
            break;
        }
        case HudIcon::Flag:  // political map
            rect(-8, -9, -6.5f, 9);
            rect(-6.5f, -8, 8, -3);
            r.overlay_rect(X(-6.5f), Y(-3), 14.5f * u, 5 * u, style::with_alpha(c, 0.55f));
            break;
        case HudIcon::Mountain:  // physical map
            tri(-10, 8, -2, -7, 6, 8);
            tri(-1, 8, 5, -2, 11, 8);
            r.overlay_triangle(X(-2), Y(-7), X(-4.6f), Y(-2.2f), X(0.6f), Y(-2.2f), hole);
            break;
        case HudIcon::Shield:  // emblems
            rect(-7, -8, 7, 1);
            tri(-7, 1, 7, 1, 0, 10);
            r.overlay_rect(X(-1), Y(-6), 2 * u, 12 * u, hole);
            r.overlay_rect(X(-5), Y(-2.5f), 10 * u, 2 * u, hole);
            break;
        case HudIcon::Legend:
            for (int k = 0; k < 3; ++k) {
                const float y = -7 + static_cast<float>(k) * 6;
                rect(-8, y, -3, y + 4);
                rect(-1, y + 1.4f, 8, y + 2.6f);
            }
            break;
        case HudIcon::Home:  // the whole world
            ring(r, cx, cy, 8 * u, 1.6f * u, c, 32);
            line(-8, 0, 8, 0, 1.2f);
            line(0, -8, 0, 8, 1.2f);
            ring(r, cx, cy, 4 * u, 1.0f * u, c, 20);
            break;
        case HudIcon::Help:
            ring(r, cx, cy, 8.5f * u, 1.6f * u, c, 32);
            ui_text("?", cx - ui_width("?", 13 * u) * 0.5f, cy + 4.6f * u, 13 * u, c);
            break;
        case HudIcon::Temple:  // religion: a pediment on columns
            tri(-10, -3, 0, -9, 10, -3);
            rect(-9, -2.5f, 9, -1);
            for (const float x : {-7.0f, -2.5f, 2.0f, 6.5f}) rect(x, -0.5f, x + 1.6f, 6.5f);
            rect(-10, 7, 10, 9);
            break;
        case HudIcon::Chart:  // evolution: a rising line over an axis
            rect(-9, -9, -7.6f, 8);
            rect(-9, 7, 10, 8.4f);
            line(-6, 4, -2, 0, 1.7f);
            line(-2, 0, 2, 2, 1.7f);
            line(2, 2, 8, -6, 1.7f);
            tri(8, -6, 4.5f, -5.6f, 7.6f, -2.6f);
            break;
    }
}

void Application::hud_hit(const game::ScreenBox& box, std::function<void()> action, std::string title, std::string tooltip) {
    hud_hits_.push_back({box, std::move(action), std::move(title), std::move(tooltip)});
    if (inside(box, mouse_x_, mouse_y_) && !hud_hits_.back().title.empty()) tooltip_ = Tooltip{hud_hits_.back().title, hud_hits_.back().tooltip};
}

// --- layout and clicks ---------------------------------------------------------------------

namespace {
constexpr int kRailButtons = 6;
constexpr int kMinimapControls = 4;
}  // namespace

void Application::layout_frame_hud() {
    const auto w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    const double aspect = projection_ ? projection_->world_width() / (projection_->max_y() - projection_->min_y()) : 2.0;
    hud_ = game::layout_hud(w, h, pixel_scale_, kRailButtons, kMinimapControls, aspect);
    hud_hits_.clear();
    hud_blockers_.clear();
    tooltip_.reset();
}

bool Application::over_hud(float x, float y) const {
    for (const game::ScreenBox& b : hud_blockers_)
        if (inside(b, x, y)) return true;
    return false;
}

bool Application::hud_click(float wx, float wy) {
    const float x = wx * pixel_scale_, y = wy * pixel_scale_;
    for (auto it = hud_hits_.rbegin(); it != hud_hits_.rend(); ++it) {
        if (!inside(it->box, x, y)) continue;
        if (it->action) {
            auto action = it->action;  // the action may rebuild hud_hits_
            action();
        }
        return true;
    }
    return over_hud(x, y);  // the bars themselves never select the map below
}

// --- top bar -------------------------------------------------------------------------------

void Application::draw_strategic_bar() {
    const float s = hud_.scale, w = hud_.top_bar.x1, bar = hud_.top_bar.y1;
    hud_blockers_.push_back(hud_.top_bar);
    renderer_->overlay_gradient(0, 0, w, bar, render::Rgba{30, 23, 15, 250}, render::Rgba{30, 23, 15, 250}, render::Rgba{16, 12, 8, 250},
                                render::Rgba{16, 12, 8, 250});
    renderer_->overlay_rect(0, bar - 2.0f * s, w, 1.6f * s, kGold);
    renderer_->overlay_rect(0, bar + 1.0f * s, w, 0.8f * s, kGoldDim);
    const float mid = bar * 0.5f;

    // Brand: an eight-pointed rose, as the one of the title screen, and the name.
    {
        const float cx = 34 * s, r = 15 * s;
        ring(*renderer_, cx, mid, r * 0.72f, 1.0f * s, kGoldDim, 32);
        for (int k = 0; k < 8; ++k) {
            const float a = static_cast<float>(k) * std::numbers::pi_v<float> / 4 - std::numbers::pi_v<float> / 2;
            const float len = k % 2 == 0 ? r : r * 0.55f, half = r * 0.16f;
            const float tx0 = cx + len * std::cos(a), ty0 = mid + len * std::sin(a);
            const float lx = cx + half * std::cos(a - std::numbers::pi_v<float> / 2), ly = mid + half * std::sin(a - std::numbers::pi_v<float> / 2);
            const float qx = cx + half * std::cos(a + std::numbers::pi_v<float> / 2), qy = mid + half * std::sin(a + std::numbers::pi_v<float> / 2);
            renderer_->overlay_triangle(cx, mid, lx, ly, tx0, ty0, k % 2 == 0 ? kGold : kGoldDim);
            renderer_->overlay_triangle(cx, mid, qx, qy, tx0, ty0, render::Rgba{70, 52, 30, 255});
        }
        disc(*renderer_, cx, mid, 2.2f * s, kWine, 12);
    }
    float x = 60 * s;
    if (map_font_ && map_font_->loaded()) {
        renderer_->overlay_font_text(*map_font_, "AETERNUM", x, mid + 9 * s, 27 * s, 3.2f * s, kGold);
        x += map_font_->measure("AETERNUM", 27 * s, 3.2f * s);
    } else {
        x += ui_text("AETERNUM", x, mid + 8 * s, 24 * s, kGold);
    }
    x += 16 * s;
    auto separator = [&](float sx) {
        renderer_->overlay_rect(sx, 9 * s, 1.0f * s, bar - 18 * s, kGoldDim);
        renderer_->overlay_triangle(sx - 3 * s, mid, sx + 0.5f * s, mid - 4 * s, sx + 4 * s, mid, kGold);
        renderer_->overlay_triangle(sx - 3 * s, mid, sx + 0.5f * s, mid + 4 * s, sx + 4 * s, mid, kGold);
    };
    separator(x);
    x += 16 * s;

    // Right: settings, speeds, pause, date (built from the right edge).
    float rx = w - 12 * s;
    const float cell = 34 * s, cy0 = mid - 15 * s;
    {
        const game::ScreenBox g{rx - 30 * s, cy0, rx, cy0 + 30 * s};
        const bool hover = inside(g, mouse_x_, mouse_y_);
        draw_hud_icon(HudIcon::Gear, (g.x0 + g.x1) * 0.5f, mid, 22 * s, hover ? kGoldBright : kGold);
        hud_hit(g, [this] { open_menu(); }, "Menu e opzioni", "Esc o F10. Salvataggi, opzioni, uscita.");
        rx = g.x0 - 12 * s;
    }
    const int speeds = clock_.speed_count();
    rx -= cell * static_cast<float>(speeds + 1);
    const float speeds_x = rx;
    for (int k = 0; k <= speeds; ++k) {
        const game::ScreenBox b{speeds_x + static_cast<float>(k) * cell, cy0, speeds_x + static_cast<float>(k + 1) * cell - 3 * s, cy0 + 30 * s};
        const bool active = k == 0 ? clock_.paused() : (!clock_.paused() && k == clock_.speed());
        const bool hover = inside(b, mouse_x_, mouse_y_);
        renderer_->overlay_rect(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0, active ? kWine : (hover ? kBronze : kGroundSoft));
        renderer_->overlay_rect(b.x0, b.y0, b.x1 - b.x0, 1.0f * s, kGoldDim);
        renderer_->overlay_rect(b.x0, b.y1 - 1.0f * s, b.x1 - b.x0, 1.0f * s, kGoldDim);
        const float bx = (b.x0 + b.x1) * 0.5f, by = (b.y0 + b.y1) * 0.5f;
        const render::Rgba ink = active ? kGoldBright : kGold;
        if (k == 0) {
            if (clock_.paused()) {
                renderer_->overlay_triangle(bx - 4 * s, by - 6 * s, bx - 4 * s, by + 6 * s, bx + 6 * s, by, ink);
            } else {
                renderer_->overlay_rect(bx - 5 * s, by - 6 * s, 3.5f * s, 12 * s, ink);
                renderer_->overlay_rect(bx + 1.5f * s, by - 6 * s, 3.5f * s, 12 * s, ink);
            }
            hud_hit(b, [this] { clock_.toggle_pause(); }, clock_.paused() ? "Riprendi" : "Pausa", "Spazio");
        } else {
            // A chevron per step of speed.
            const float cw = 3.6f * s, total = cw * static_cast<float>(k) + 1.2f * s * static_cast<float>(k - 1);
            float px = bx - total * 0.5f;
            for (int c = 0; c < k; ++c) {
                renderer_->overlay_triangle(px, by - 5 * s, px, by + 5 * s, px + cw, by, ink);
                px += cw + 1.2f * s;
            }
            const sim::Speed& sp = clock_.config().speeds[static_cast<std::size_t>(k - 1)];
            hud_hit(b, [this, k] {
                clock_.set_speed(k);
                clock_.set_paused(false);
            },
                    "Velocità " + std::to_string(k) + ": " + sp.name, std::to_string(static_cast<int>(sp.days_per_second)) + " giorni al secondo (PagSu/PagGiù)");
        }
    }
    rx = speeds_x - 12 * s;
    const std::string date = sim_ ? sim::format_it(sim_->state().date()) : std::string("—");
    const float date_size = 21 * s;
    const float dw = ui_width(date, date_size) + 28 * s;
    const game::ScreenBox plaque{rx - dw, mid - 16 * s, rx, mid + 16 * s};
    renderer_->overlay_rect(plaque.x0, plaque.y0, dw, plaque.y1 - plaque.y0, kGroundSoft);
    renderer_->overlay_rect(plaque.x0, plaque.y0, dw, 1.0f * s, kGold);
    renderer_->overlay_rect(plaque.x0, plaque.y1 - 1.0f * s, dw, 1.0f * s, kGold);
    ui_text(date, plaque.x0 + 14 * s, mid + 7 * s, date_size, kText);
    std::string status;
    if (!sim_) status = "nessuna campagna";
    else if (sim_->finished()) status = "campagna conclusa";
    else if (clock_.paused()) status = "in pausa";
    else status = clock_.current().name + ", " + std::to_string(static_cast<int>(clock_.current().days_per_second)) + " giorni al secondo";
    hud_hit(plaque, nullptr, date, status + (campaign_ ? ". Campagna: " + campaign_->name + " (" + campaign_->status + ")" : std::string()));
    const float right_limit = plaque.x0 - 14 * s;
    if (clock_.paused() && sim_ && !sim_->finished()) {
        const float ps = 13 * s, pw = ui_width("IN PAUSA", ps, true);
        if (right_limit - pw > x + 80 * s) ui_text("IN PAUSA", right_limit - pw, mid + 5 * s, ps, kBad, true);
    }

    // Indicators of the governed state: real values only (game::strategic_indicators).
    const std::string player = sim_ ? sim_->state().player : std::string{};
    const world::Nation* nation = campaign_ && !player.empty() ? campaign_->nation(player) : nullptr;
    if (!nation) {
        ui_text(sim_ ? "Osservatore: nessuno Stato governato" : "Nessuna campagna in corso", x, mid + 6 * s, 16 * s, kTextDim);
        return;
    }
    const game::ScreenBox emblem{x, mid - 15 * s, x + 30 * s, mid + 15 * s};
    if (const auto sym = state_symbols_.find(player); sym != state_symbols_.end()) {
        draw_symbol_box(sym->second, emblem.x0, emblem.y0, 30 * s, 30 * s, 1.0f, kGoldDim, false);
    } else {
        renderer_->overlay_rect(emblem.x0, emblem.y0, 30 * s, 30 * s, render::Rgba{nation->color[0], nation->color[1], nation->color[2], 255});
    }
    hud_hit(emblem, [this, player] { open_nation_panel(player, "Panoramica"); }, nation->name, "Lo Stato governato: un clic apre il suo pannello.");
    x = emblem.x1 + 14 * s;
    const auto indicators = game::strategic_indicators(sim_->state(), economy_rules_ ? &*economy_rules_ : nullptr, player);
    const float vs = 21 * s, ds = 15 * s, icon = 25 * s;
    for (const game::Indicator& ind : indicators) {
        const float vw = ui_width(ind.value, vs), dwid = ind.delta.empty() ? 0.0f : ui_width(ind.delta, ds) + 5 * s;
        const float need = icon + 7 * s + vw + dwid;
        if (x + need > right_limit - 70 * s) break;  // narrow window: the last ones give way to the date
        const HudIcon kind = [&] {
            switch (ind.icon) {
                case game::IndicatorIcon::Treasury: return HudIcon::Coin;
                case game::IndicatorIcon::Stability: return HudIcon::Scales;
                case game::IndicatorIcon::Debt: return HudIcon::Debt;
                case game::IndicatorIcon::Provinces: return HudIcon::Banner;
                case game::IndicatorIcon::Army: return HudIcon::Swords;
                case game::IndicatorIcon::Wars: return HudIcon::War;
            }
            return HudIcon::Coin;
        }();
        const game::ScreenBox box{x - 6 * s, 6 * s, x + need + 6 * s, bar - 6 * s};
        if (inside(box, mouse_x_, mouse_y_)) renderer_->overlay_rect(box.x0, box.y0, box.x1 - box.x0, box.y1 - box.y0, render::Rgba{70, 50, 28, 120});
        draw_hud_icon(kind, x + icon * 0.5f, mid, icon, kGold);
        float tx = x + icon + 7 * s;
        tx += ui_text(ind.value, tx, mid + 6.5f * s, vs, kText);
        if (!ind.delta.empty()) ui_text(ind.delta, tx + 5 * s, mid + 6 * s, ds, ind.trend > 0 ? kGood : (ind.trend < 0 ? kBad : kTextDim));
        hud_hit(box, nullptr, ind.title, ind.tooltip);
        x += need + 20 * s;
    }
}

// --- left bar ------------------------------------------------------------------------------

void Application::draw_rail() {
    const std::string player = sim_ ? sim_->state().player : std::string{};
    if (hud_.rail.empty() || player.empty() || !campaign_ || !campaign_->nation(player)) return;
    const float s = hud_.scale;
    hud_blockers_.push_back(hud_.rail_box);
    draw_ornate_frame(hud_.rail_box, kGround, s);
    struct Entry {
        HudIcon icon;
        const char* tab;  // panel tab, or "" for the journal
        const char* title;
        const char* tip;
    };
    static const Entry entries[kRailButtons] = {
        {HudIcon::Crown, "Governo", "Governo", "Forma di governo e Stato superiore del tuo Stato."},
        {HudIcon::People, "Società", "Società", "Religione, cultura e lingue della corte."},
        {HudIcon::Coin, "Economia", "Economia", "Conti del mese, tasse, prestiti, investimenti e reclutamento."},
        {HudIcon::Swords, "Guerra", "Guerra ed eserciti", "Guerre in corso, province occupate, dichiarazioni e paci."},
        {HudIcon::Seal, "Diplomazia", "Diplomazia", "Rapporti politici registrati nello scenario."},
        {HudIcon::Book, "", "Registro", "Gli avvenimenti dello Stato e del mondo (J)."},
    };
    for (std::size_t i = 0; i < hud_.rail.size() && i < std::size(entries); ++i) {
        const game::ScreenBox& b = hud_.rail[i];
        const Entry& e = entries[i];
        const bool journal = e.tab[0] == '\0';
        const bool active = journal ? journal_open_ : (state_.open && state_.owner == player && card_tab_title_ == e.tab);
        const bool hover = inside(b, mouse_x_, mouse_y_);
        const float cx = (b.x0 + b.x1) * 0.5f, cy = (b.y0 + b.y1) * 0.5f, r = (b.x1 - b.x0) * 0.5f;
        disc(*renderer_, cx, cy, r, active ? kWine : (hover ? kBronze : kGroundSoft), 32);
        ring(*renderer_, cx, cy, r, 1.6f * s, active || hover ? kGoldBright : kGold, 40);
        ring(*renderer_, cx, cy, r - 3.5f * s, 0.8f * s, kGoldDim, 40);
        draw_hud_icon(e.icon, cx, cy, r * 1.05f, active ? kGoldBright : kGold);
        const std::string tab = e.tab;
        hud_hit(b,
                [this, journal, tab, active] {
                    if (journal) {
                        journal_open_ = !journal_open_;
                    } else if (active) {
                        close_state_card();
                    } else {
                        open_player_panel(tab);
                    }
                },
                e.title, e.tip);
    }
}

// --- minimap -------------------------------------------------------------------------------

void Application::minimap_jump(float x, float y) {
    game::MinimapGeometry g{hud_.minimap, projection_->world_width(), projection_->min_y(), projection_->max_y()};
    camera_->set_center(g.to_world(std::clamp(x, hud_.minimap.x0, hud_.minimap.x1), std::clamp(y, hud_.minimap.y0, hud_.minimap.y1)));
}

void Application::draw_minimap() {
    if (!projection_) return;
    const float s = hud_.scale;
    hud_blockers_.push_back(hud_.minimap_frame);
    draw_ornate_frame(hud_.minimap_frame, kGround, s);
    const game::ScreenBox& m = hud_.minimap;
    if (minimap_texture_ != 0) renderer_->overlay_image(minimap_texture_, m.x0, m.y0, m.x1 - m.x0, m.y1 - m.y0);
    else renderer_->overlay_rect(m.x0, m.y0, m.x1 - m.x0, m.y1 - m.y0, render::Rgba{24, 40, 60, 255});
    renderer_->overlay_rect(m.x0, m.y0, m.x1 - m.x0, 1.0f * s, kGoldDim);
    renderer_->overlay_rect(m.x0, m.y1 - 1.0f * s, m.x1 - m.x0, 1.0f * s, kGoldDim);
    // The view of the main map, split in two where it crosses the date line.
    game::MinimapGeometry g{m, projection_->world_width(), projection_->min_y(), projection_->max_y()};
    for (const game::ScreenBox& v : g.view(camera_->left(), camera_->right(), camera_->bottom(), camera_->top())) {
        const float vw = std::max(v.x1 - v.x0, 3 * s), vh = std::max(v.y1 - v.y0, 3 * s);
        for (const auto& [c, t] : {std::pair{render::Rgba{16, 12, 8, 220}, 3.0f * s}, std::pair{kGoldBright, 1.4f * s}}) {
            renderer_->overlay_line(v.x0, v.y0, v.x0 + vw, v.y0, t, c);
            renderer_->overlay_line(v.x0, v.y0 + vh, v.x0 + vw, v.y0 + vh, t, c);
            renderer_->overlay_line(v.x0, v.y0, v.x0, v.y0 + vh, t, c);
            renderer_->overlay_line(v.x0 + vw, v.y0, v.x0 + vw, v.y0 + vh, t, c);
        }
    }
    hud_hit(m, nullptr, "", "");  // the jump is done on press (drag to move the view)
    // Controls under the map: layers and views (the map modes are in the selector, draw_map_lens).
    struct Control {
        HudIcon icon;
        bool active;
        std::function<void()> action;
        const char* title;
        const char* tip;
    };
    const Control controls[kMinimapControls] = {
        {HudIcon::Shield, show_emblems_, [this] { show_emblems_ = !show_emblems_; }, "Stemmi sulla mappa", "Tasto C"},
        {HudIcon::Legend, show_legend_, [this] { show_legend_ = !show_legend_; }, "Legenda", "Colori, capitali, occupazioni"},
        {HudIcon::Home, false, [this] { camera_->fit_world(); }, "Vista del mondo", "Tasto H"},
        {HudIcon::Help, show_help_, [this] { show_help_ = !show_help_; }, "Comandi", "F1: tasti e mouse"},
    };
    for (std::size_t i = 0; i < hud_.minimap_controls.size(); ++i) {
        const game::ScreenBox& b = hud_.minimap_controls[i];
        const Control& c = controls[i];
        const bool hover = inside(b, mouse_x_, mouse_y_);
        renderer_->overlay_rect(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0, c.active ? kWine : (hover ? kBronze : kGroundSoft));
        renderer_->overlay_rect(b.x0, b.y1 - 1.2f * s, b.x1 - b.x0, 1.2f * s, c.active ? kGoldBright : kGoldDim);
        draw_hud_icon(c.icon, (b.x0 + b.x1) * 0.5f, (b.y0 + b.y1) * 0.5f, 18 * s, c.active ? kGoldBright : kGold);
        hud_hit(b, c.action, c.title, c.tip);
    }
}

// --- tooltip -------------------------------------------------------------------------------

void Application::draw_hud_tooltip() {
    if (!tooltip_ || (tooltip_->title.empty() && tooltip_->text.empty())) return;
    renderer_->flush_overlay();  // over the panels' text and images
    const float s = hud_.scale;
    const float ts = 16 * s, bs = 14 * s, max_w = 340 * s, pad = 10 * s;
    std::vector<std::string> lines;
    std::string current;
    for (std::size_t pos = 0; pos <= tooltip_->text.size();) {
        std::size_t next = tooltip_->text.find(' ', pos);
        if (next == std::string::npos) next = tooltip_->text.size();
        const std::string word = tooltip_->text.substr(pos, next - pos);
        const std::string candidate = current.empty() ? word : current + " " + word;
        if (!current.empty() && ui_width(candidate, bs) > max_w) {
            lines.push_back(current);
            current = word;
        } else {
            current = candidate;
        }
        pos = next + 1;
    }
    if (!current.empty()) lines.push_back(current);
    float width = ui_width(tooltip_->title, ts);
    for (const std::string& l : lines) width = std::max(width, ui_width(l, bs));
    const float height = (tooltip_->title.empty() ? 0 : ts + 6 * s) + static_cast<float>(lines.size()) * (bs + 5 * s);
    const auto vw = static_cast<float>(camera_->viewport_width()), vh = static_cast<float>(camera_->viewport_height());
    float x = mouse_x_ + 18 * s, y = mouse_y_ + 20 * s;
    if (x + width + 2 * pad > vw - 8 * s) x = mouse_x_ - width - 2 * pad - 12 * s;
    if (y + height + 2 * pad > vh - 8 * s) y = mouse_y_ - height - 2 * pad - 12 * s;
    const game::ScreenBox box{x, y, x + width + 2 * pad, y + height + 2 * pad};
    renderer_->overlay_rect(box.x0 - 1.2f * s, box.y0 - 1.2f * s, box.x1 - box.x0 + 2.4f * s, box.y1 - box.y0 + 2.4f * s, kGold);
    renderer_->overlay_rect(box.x0, box.y0, box.x1 - box.x0, box.y1 - box.y0, render::Rgba{22, 17, 12, 250});
    float ty = y + pad;
    if (!tooltip_->title.empty()) {
        ui_text(tooltip_->title, x + pad, ty + ts * 0.82f, ts, kGoldBright);
        ty += ts + 6 * s;
    }
    for (const std::string& l : lines) {
        ui_text(l, x + pad, ty + bs * 0.82f, bs, kText);
        ty += bs + 5 * s;
    }
}

// --- panels opened from the bars -----------------------------------------------------------

void Application::open_nation_panel(const std::string& tag, const std::string& tab) {
    if (!campaign_ || !world_) return;
    const world::Nation* n = campaign_->nation(tag);
    if (!n) return;
    // The panel shows a state through one of its provinces: the capital if it holds it.
    std::optional<std::uint32_t> at;
    const auto index_of = [&](const std::string& id) -> std::optional<std::uint32_t> {
        if (const world::ProvinceRecord* p = world_->province(id)) return static_cast<std::uint32_t>(p - world_->provinces.data());
        return std::nullopt;
    };
    if (const world::ProvinceState* cap = campaign_->state(n->capital); cap && cap->owner == tag) at = index_of(n->capital);
    if (!at) {
        for (const auto& [id, st] : campaign_->provinces)
            if (st.owner == tag) {
                at = index_of(id);
                if (at) break;
            }
    }
    if (!at) {
        notify(n->name + ": nessuna provincia nello scenario, il pannello non ha un territorio da mostrare.");
        return;
    }
    state_.province = at;
    state_.owner = tag;
    state_.open = true;
    state_.tab = 0;
    card_tab_request_ = tab;
    card_scroll_ = 0;
    update_state_highlight();
}

void Application::open_player_panel(const std::string& tab) {
    if (sim_ && !sim_->state().player.empty()) open_nation_panel(sim_->state().player, tab);
}

// --- offscreen maps ------------------------------------------------------------------------

namespace {

// Renders the map once into a texture of w x h pixels with the camera `cam`.
gl::GLuint render_map_texture(render::MapRenderer& renderer, const map::Camera& cam, const render::FrameOptions& options, gl::GLuint old) {
    render::OffscreenTarget target;
    if (!target.create(cam.viewport_width(), cam.viewport_height(), 4).empty()) return old;
    target.bind();
    renderer.render(cam, options);
    const std::vector<std::uint8_t> pixels = target.read_rgba();
    render::OffscreenTarget::unbind();
    std::vector<std::uint8_t> opaque = pixels;
    for (std::size_t i = 3; i < opaque.size(); i += 4) opaque[i] = 255;
    if (old != 0) render::MapRenderer::destroy_texture(old);
    return render::MapRenderer::create_image_texture(cam.viewport_width(), cam.viewport_height(), opaque.data());
}

}  // namespace

void Application::refresh_offscreen_maps() {
    if (!projection_ || !renderer_ || editing()) return;
    const Uint64 now = SDL_GetTicks();
    // Minimap: the whole world, redrawn when colours or holders change, at most every 2 s.
    if (minimap_dirty_ && (minimap_texture_ == 0 || now - minimap_rendered_at_ > 2000)) {
        const int mw = 640;
        const double aspect = projection_->world_width() / (projection_->max_y() - projection_->min_y());
        map::Camera cam(projection_->world_width(), projection_->min_y(), projection_->max_y());
        cam.set_viewport(mw, std::max(1, static_cast<int>(std::lround(mw / aspect))));
        cam.fit_world();
        render::FrameOptions o;
        o.mode = mode_;
        o.detail = map::DetailLevel::Coarse110m;
        o.show_rivers = false;
        o.show_occupation = show_occupation_;
        minimap_texture_ = render_map_texture(*renderer_, cam, o, minimap_texture_);
        minimap_dirty_ = false;
        minimap_rendered_at_ = now;
    }
    // The panel's header: the selected state's territory, drawn once per state and mode.
    if (state_.open && campaign_ && !state_.owner.empty() && world_ && hud_.panel.x1 > hud_.panel.x0) {
        const std::string key = state_.owner + "/" + std::to_string(static_cast<int>(mode_));
        if (key != card_map_key_) {
            double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
            for (const auto& [id, st] : campaign_->provinces) {
                if (st.owner != state_.owner) continue;
                const world::ProvinceRecord* p = world_->province(id);
                if (!p) continue;
                const geo::Vec2 q = projection_->forward(p->label_point);
                x0 = std::min(x0, q.x), x1 = std::max(x1, q.x), y0 = std::min(y0, q.y), y1 = std::max(y1, q.y);
            }
            if (x0 <= x1) {
                const int hw = std::max(64, static_cast<int>(hud_.panel.x1 - hud_.panel.x0));
                const int hh = std::max(32, static_cast<int>(150 * hud_.scale));
                map::Camera cam(projection_->world_width(), projection_->min_y(), projection_->max_y());
                cam.set_viewport(hw, hh);
                // The territory in the right two thirds (the name stands on the left), with a margin.
                const double span_x = std::max(x1 - x0, 1.0) * 2.4 + 4.0, span_y = std::max(y1 - y0, 1.0) * 1.5 + 3.0;
                cam.set_pixels_per_unit(std::min(hw / span_x, hh / span_y));
                cam.set_center({(x0 + x1) * 0.5 - (hw * 0.27) / cam.pixels_per_unit(), (y0 + y1) * 0.5});
                render::FrameOptions o;
                o.mode = mode_;
                o.detail = map::choose_detail(cam.pixels_per_unit());
                o.show_rivers = show_rivers_;
                o.show_occupation = show_occupation_;
                card_map_texture_ = render_map_texture(*renderer_, cam, o, card_map_texture_);
                card_map_key_ = key;
            }
        }
    }
}

}  // namespace aeternum::app

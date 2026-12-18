// The strategic interface around the map (docs/interface.md): top bar with the
// governed state's indicators and the time, navigation column with the state's
// panels, minimap with the view, messages and toasts. What the numbers say comes
// from game::strategic_indicators and the campaign log; this file only lays it
// out. Since phase 2.5 the chrome is made of interface components (ui::Context):
// the player's scale, the router, the focus order and the tooltips of the rest.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "app/application.hpp"
#include "app/style.hpp"
#include "game/court_view.hpp"
#include "render/offscreen.hpp"
#include "sim/date.hpp"
#include "ui/canvas.hpp"
#include "ui/components.hpp"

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
constexpr int kRailButtons = 7;
constexpr int kMinimapControls = 5;
}  // namespace

void Application::layout_frame_hud() {
    const auto w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    const double aspect = projection_ ? projection_->world_width() / (projection_->max_y() - projection_->min_y()) : 2.0;
    // Phase 2.5: the bar, the column and the minimap in the interface's logical units (its scale is the player's).
    const float chrome = ui_ ? ui_->scale() : 0.0f;
    hud_ = game::layout_hud(w, h, pixel_scale_, kRailButtons, kMinimapControls, aspect, chrome);
    if (ui_) chrome_ = game::layout_chrome(w / chrome, h / chrome, kRailButtons, kMinimapControls, aspect);
    hud_hits_.clear();
    // The surfaces of the last frame, for the labels of this one (drawn before the panels are).
    frame_blockers_ = hud_blockers_;
    frame_blockers_.insert(frame_blockers_.end(), panel_blockers_.begin(), panel_blockers_.end());
    hud_blockers_.clear();
    panel_blockers_.clear();
    legend_box_ = {0, 0, 0, 0};  // set again by the legend drawn this frame, if any (phase 2.4: a hidden one blocked labels)
    tooltip_.reset();
}

bool Application::over_hud(float x, float y) const {
    for (const game::ScreenBox& b : hud_blockers_)
        if (inside(b, x, y)) return true;
    if (ui_) {  // the chrome is made of components: where the router has one of them
        const ui::Hit* h = ui_->router().at(x / ui_->scale(), y / ui_->scale());
        if (h != nullptr && h->id.starts_with("hud.")) return true;
    }
    return false;
}

bool Application::over_panel(float x, float y) const {
    for (const game::ScreenBox& b : panel_blockers_)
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

// --- the state played ----------------------------------------------------------------------

const Application::PlayerView& Application::player_view(bool fresh) {
    const std::string player = sim_ ? sim_->state().player : std::string{};
    const Uint64 now = SDL_GetTicks();
    const std::size_t log = sim_ ? sim_->state().log.size() : 0;
    // Phase 2.11: the titles of the state played's tabs. Until 2.10 the whole model was built for them every 2 s while
    // the log grew (12–14 ms in one frame, with the panel closed too). Now, when due as before (the log grew and 2 s
    // passed, another state played, a fresh view asked): the panel's model when it shows that state; otherwise the base
    // (header, facts, symbol, diplomacy: a tenth of a millisecond) and, since 2.12, only the titles of the other parts
    // (card_part_titles: the builders' own conditions). Until 2.12 those parts were built, one per frame, for their
    // titles alone: the war part of a large state at war is 4-5 ms, the bar's p99.
    const bool due = fresh || player != player_view_.player || player_view_.built_at == 0 || (now - player_view_.built_at >= 2000 && log != player_view_.log_size);
    const Uint64 t0 = SDL_GetPerformanceCounter();
    std::vector<std::string> tabs;
    bool have_tabs = false;
    const auto titles_of = [&](const game::StateCard& card) {
        tabs.clear();
        if (card.is_state) tabs.emplace_back("Panoramica");
        for (const game::CardTab& t : card.tabs) tabs.push_back(t.title);
        have_tabs = true;
    };
    if (!player.empty() && campaign_) {
        if (const auto at = nation_province(player)) {
            const game::StateSelection sel{at, player, true, 0};
            if (!card_cache_on_ || !card_parts_on_) {  // as in 2.10 (scripts "card cache off|whole"): the whole model
                if (due) {
                    game::StateCard whole;
                    if (build_card(whole, sel)) titles_of(whole);
                }
            } else if (panel_slide_.visible() && card_shown_.owner == player && card_parts_.built[0]) {
                if (due || player_view_model_builds_ != card_cache_.builds) titles_of(card_model_);  // no copy of the model
                player_view_model_builds_ = card_cache_.builds;
            } else if (due && build_card_part(player_parts_, game::CardPart::Base, sel)) {
                for (std::size_t i = 1; i < game::kCardParts; ++i) {
                    std::vector<game::CardTab>& out = player_parts_.tabs[i];
                    out.clear();
                    for (std::string& title : card_part_titles(player_parts_, static_cast<game::CardPart>(i))) out.push_back(game::CardTab{std::move(title), {}, {}});
                }
                titles_of(compose_card(player_parts_));
            }
        }
    }
    const bool tabs_changed = have_tabs && tabs != player_view_.tabs;
    if (!due && !tabs_changed) return player_view_;
    if (!have_tabs) tabs = player_view_.tabs;
    PlayerView v;
    v.player = player;
    v.built_at = now | 1;
    v.log_size = log;
    v.tabs = std::move(tabs);
    if (!player.empty() && campaign_) {
        if (sim_ && dynasty_rules_) {
            const game::CourtView court = game::court_view(sim_->state(), *dynasty_rules_, player);
            if (court.ruler) v.ruler = court.ruler->name + (court.ruler->title.empty() ? std::string() : ", " + court.ruler->title);
            else if (court.government) v.ruler = court.government->full_name;
        }
        if (v.ruler.empty())
            if (const world::Nation* n = campaign_->nation(player)) v.ruler = n->ruler;
    }
    player_view_ = std::move(v);
    player_view_ms_ = static_cast<double>(SDL_GetPerformanceCounter() - t0) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
    return player_view_;
}

// --- chrome: bar, column, minimap ----------------------------------------------------------

namespace {

ui::Rect rect_of(const game::ScreenBox& b) { return ui::Rect{b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0}; }

// Where each indicator leads: the tab of the national panel that explains it.
const char* indicator_tab(game::IndicatorIcon icon) {
    switch (icon) {
        case game::IndicatorIcon::Treasury:
        case game::IndicatorIcon::Debt: return "Economia";
        case game::IndicatorIcon::Stability: return "Politica";
        case game::IndicatorIcon::Provinces: return "Panoramica";
        case game::IndicatorIcon::Army:
        case game::IndicatorIcon::Wars: return "Guerra";
    }
    return "Panoramica";
}

const char* indicator_icon(game::IndicatorIcon icon) {
    switch (icon) {
        case game::IndicatorIcon::Treasury: return "hud.treasury";
        case game::IndicatorIcon::Stability: return "hud.stability";
        case game::IndicatorIcon::Debt: return "hud.debt";
        case game::IndicatorIcon::Provinces: return "hud.provinces";
        case game::IndicatorIcon::Army: return "hud.army";
        case game::IndicatorIcon::Wars: return "hud.wars";
    }
    return "hud.treasury";
}

// The indicator's own name (its title also carries the value).
const char* indicator_name(game::IndicatorIcon icon) {
    switch (icon) {
        case game::IndicatorIcon::Treasury: return "Tesoro";
        case game::IndicatorIcon::Stability: return "Stabilità";
        case game::IndicatorIcon::Debt: return "Debito";
        case game::IndicatorIcon::Provinces: return "Province";
        case game::IndicatorIcon::Army: return "Esercito";
        case game::IndicatorIcon::Wars: return "Guerre";
    }
    return "";
}

// Secondary indicators: grouped under «Altro» when the bar is compact (below 1366 logical units).
bool secondary(game::IndicatorIcon icon) { return icon == game::IndicatorIcon::Provinces || icon == game::IndicatorIcon::Army; }

}  // namespace

void Application::draw_chrome() {
    if (!ui_) return;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    ui::Context& c = *ui_;
    const ui::Layer was = c.layer();
    c.set_layer(ui::Layer::Hud);
    identity_emblem_ = {0, 0, 0, 0};
    hud_report_ = HudReport{};
    draw_top_bar();
    if (!editing()) {
        draw_navigation();
        draw_minimap_chrome();
    }
    c.set_layer(was);
    // Drawn now, under the native panels that follow (journal, army, war, legends, the old national panel).
    renderer_->flush_overlay();
    ui::RendererCanvas canvas(*renderer_, ui_fonts_, c.scale());
    c.draw_layer_now(canvas, ui::Layer::Hud);
    // The emblem of the state played: an image of the heraldry, drawn by the native panel's code over the bar.
    if (identity_emblem_.x1 > identity_emblem_.x0) {
        const float s = c.scale();
        if (const auto sym = state_symbols_.find(player_view_.player); sym != state_symbols_.end()) {
            draw_symbol_box(sym->second, identity_emblem_.x0 * s, identity_emblem_.y0 * s, (identity_emblem_.x1 - identity_emblem_.x0) * s,
                            (identity_emblem_.y1 - identity_emblem_.y0) * s, 1.0f, kGoldDim, false);
        }
    }
    chrome_cpu_ms_ = static_cast<double>(SDL_GetPerformanceCounter() - t0) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
}

void Application::draw_top_bar() {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const ui::Rect bar = rect_of(chrome_.top_bar);
    c.block("hud.bar", bar);
    c.fill(bar, t.color("surface.primary"));
    c.fill(ui::Rect{0, bar.h - 1, bar.w, 1}, t.color("accent.gold", 0.85f));
    const float pad = t.size("space.3"), gap = t.size("space.2"), ctrl = t.size("control.compact");
    const float cy = (bar.h - ctrl) * 0.5f;
    const float body = t.size("font.md"), small = t.size("font.xs");

    // The right group (messages, date, time, menu) is measured first and drawn last: the middle gets what is left, and
    // the Tab order reads left to right.
    const bool campaign = sim_.has_value();
    const int unread = inbox_.unread();
    const std::string count = unread > 99 ? std::string("99+") : std::to_string(unread);
    const float badge = unread > 0 ? c.text_width(ui::Face::UiBold, small, count) + 8 : 0.0f;
    const int speed = clock_.speed(), speeds = clock_.speed_count();
    const bool finished = campaign && sim_->finished();
    const std::string date = campaign ? sim::format_it(sim_->state().date()) : std::string("—");
    std::string status;
    if (!campaign) status = "Nessuna campagna";
    else if (finished) status = "Campagna conclusa";
    else if (clock_.paused()) status = "In pausa · velocità " + std::to_string(speed) + " di " + std::to_string(speeds);
    else status = clock_.current().name + " · " + std::to_string(speed) + " di " + std::to_string(speeds);
    const float dw = std::max(c.text_width(ui::Face::UiBold, body, date, true), c.text_width(ui::Face::UiBold, small, status)) + gap;
    const float s1 = t.size("space.1"), s3 = t.size("space.3"), s4 = t.size("space.4");
    const float right_w = (ctrl + badge) + s4 + dw + s3 + (3 * ctrl + 2 * s1) + s4 + ctrl + pad;
    const float right_limit = bar.w - right_w - s4;
    draw_bar_state(right_limit);

    // --- right: messages, date, time, menu ---
    float rx = right_limit + s4;
    {
        // Messages: the envelope and how many are unread.
        const float w = ctrl + badge;
        const ui::Rect box{rx, cy, w, ctrl};
        const ui::Interaction in = c.interact("hud.messages", box, campaign, true);
        const bool open = c.menu_open("hud.messages");
        if (open || in.hovered) c.fill(box, t.color(open ? "surface.raised" : "surface.secondary"), t.size("radius.control"));
        c.icon("hud.messages", ui::Rect{rx + (ctrl - t.size("icon.md")) * 0.5f, cy + (ctrl - t.size("icon.md")) * 0.5f, t.size("icon.md"), t.size("icon.md")},
               t.color(campaign ? "text.gold" : "text.disabled"));
        if (unread > 0) {
            const ui::Rect b{rx + ctrl - 2, cy + 3, badge, c.line_height(ui::Face::UiBold, small)};
            c.fill(b, t.color("button.gold"), t.size("radius.control"));
            c.text(ui::Face::UiBold, small, count, b.x + 4, c.centred_baseline(ui::Face::UiBold, small, b.y, b.h), t.color("ink.document"));
        }
        ui::focus_ring(c, "hud.messages", box);
        ui::TooltipContent tip;
        tip.title = "Messaggi";
        tip.text = !campaign ? std::string("Nessuna campagna in corso.")
                   : unread == 0 ? std::string("Nessun messaggio non letto.")
                                 : std::to_string(unread) + (unread == 1 ? " messaggio non letto." : " messaggi non letti.");
        tip.consequence = "Un clic mostra gli ultimi avvenimenti; il registro completo è sotto.";
        tip.shortcut = "ui.messages";
        c.tooltip("hud.messages", std::move(tip));
        if (in.triggered()) toggle_messages();
        rx += w + s4;
    }
    {
        // Date and the state of time, two lines.
        const ui::Rect dbox{rx, 6, dw, bar.h - 12};
        (void)c.interact("hud.date", dbox, true, false);
        const float lh = c.line_height(ui::Face::UiBold, body), sh = c.line_height(ui::Face::UiBold, small);
        const float top = (bar.h - lh - sh) * 0.5f;
        c.text(ui::Face::UiBold, body, date, rx, c.centred_baseline(ui::Face::UiBold, body, top, lh), t.color("text.primary"), true);
        c.text(ui::Face::UiBold, small, status, rx, c.centred_baseline(ui::Face::UiBold, small, top + lh, sh),
               t.color(clock_.paused() && campaign && !finished ? "status.warning" : "text.secondary"));
        ui::TooltipContent tip;
        tip.title = date;
        tip.text = campaign ? (clock_.paused() ? std::string("Il tempo è fermo.") : status + ", " + std::to_string(static_cast<int>(clock_.current().days_per_second)) +
                                                                                      " giorni al secondo.")
                            : std::string("Nessuna campagna in corso.");
        if (campaign_) tip.consequence = "Campagna: " + campaign_->name + " (" + campaign_->status + ").";
        tip.shortcut = "game.pause";
        c.tooltip("hud.date", std::move(tip));
        rx += dw + s3;
    }
    {
        // Time: slower, pause or resume, faster; the levels of SimulationClock only.
        ui::ButtonOptions slower = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        slower.enabled = campaign && speed > 1;
        slower.reason = !campaign ? "Nessuna campagna in corso." : "È già la velocità più bassa.";
        slower.description = speed > 1 ? "Passa a «" + clock_.config().speeds[static_cast<std::size_t>(speed - 2)].name + "»." : std::string();
        slower.command = "game.slower";
        if (ui::icon_button(c, "hud.time.slower", "time.slower", ui::Rect{rx, cy, ctrl, ctrl}, slower)) clock_.slower();
        rx += ctrl + s1;
        ui::ButtonOptions pause = ui::ButtonOptions::of(clock_.paused() ? ui::ButtonStyle::Primary : ui::ButtonStyle::Secondary);
        pause.enabled = campaign && !finished;
        pause.reason = !campaign ? "Nessuna campagna in corso." : "La campagna è conclusa.";
        pause.description = clock_.paused() ? "I giorni riprendono a scorrere." : "Ferma lo scorrere dei giorni.";
        pause.command = "game.pause";
        if (ui::icon_button(c, "hud.time.pause", clock_.paused() ? "time.play" : "time.pause", ui::Rect{rx, cy, ctrl, ctrl}, pause)) clock_.toggle_pause();
        rx += ctrl + s1;
        ui::ButtonOptions faster = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        faster.enabled = campaign && speed < speeds;
        faster.reason = !campaign ? "Nessuna campagna in corso." : "È già la velocità più alta.";
        faster.description = speed < speeds ? "Passa a «" + clock_.config().speeds[static_cast<std::size_t>(speed)].name + "»." : std::string();
        faster.command = "game.faster";
        if (ui::icon_button(c, "hud.time.faster", "time.faster", ui::Rect{rx, cy, ctrl, ctrl}, faster)) clock_.faster();
        rx += ctrl + s4;
    }
    {
        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        o.description = "Ferma il tempo e apre il menu: riprendi, salva, opzioni, abbandona la partita.";
        o.command = "game.menu";
        if (ui::icon_button(c, "hud.menu", "app.options", ui::Rect{rx, cy, ctrl, ctrl}, o)) open_pause();
    }
}

// The left and the middle of the bar: the state played (or the observer), its indicators, «Altro».
void Application::draw_bar_state(float right_limit) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const ui::Rect bar = rect_of(chrome_.top_bar);
    const float pad = t.size("space.3"), gap = t.size("space.2"), ctrl = t.size("control.compact");
    const float cy = (bar.h - ctrl) * 0.5f;
    const float body = t.size("font.md"), small = t.size("font.xs");
    const bool campaign = sim_.has_value();

    // --- left: the state played (emblem, name, ruler), or the observer ---
    float x = pad;
    const PlayerView& pv = player_view();
    const world::Nation* nation = campaign_ && !pv.player.empty() ? campaign_->nation(pv.player) : nullptr;
    const float name_size = t.size("font.lg");
    const float max_identity = chrome_.compact ? 210.0f : 300.0f;
    if (nation) {
        const float ew = 36, eh = 26;
        const float tw = std::min(max_identity - ew - gap, std::max(c.text_width(ui::Face::Historic, name_size, nation->name), c.text_width(ui::Face::Ui, small, pv.ruler)));
        const ui::Rect box{x - 4, 5, ew + gap + tw + 8, bar.h - 10};
        const ui::Interaction in = c.interact("hud.identity", box, true, true);
        if (in.hovered) c.fill(box, t.color("surface.raised"), t.size("radius.control"));
        const ui::Rect emblem{x, (bar.h - eh) * 0.5f, ew, eh};
        if (state_symbols_.contains(pv.player)) identity_emblem_ = {emblem.x, emblem.y, emblem.x + emblem.w, emblem.y + emblem.h};
        else c.fill(emblem, ui::Rgba{nation->color[0], nation->color[1], nation->color[2], 255});
        c.frame(emblem, 1, t.color("accent.gold"));
        const float tx = x + ew + gap;
        const float nh = c.line_height(ui::Face::Historic, name_size, "title"), rh = c.line_height(ui::Face::Ui, small);
        const float top = (bar.h - nh - (pv.ruler.empty() ? 0 : rh)) * 0.5f;
        c.text(ui::Face::Historic, name_size, c.ellipsize(ui::Face::Historic, name_size, nation->name, tw), tx,
               c.centred_baseline(ui::Face::Historic, name_size, top, nh), t.color("text.gold"));
        if (!pv.ruler.empty())
            c.text(ui::Face::Ui, small, c.ellipsize(ui::Face::Ui, small, pv.ruler, tw), tx, c.centred_baseline(ui::Face::Ui, small, top + nh, rh), t.color("text.secondary"));
        ui::focus_ring(c, "hud.identity", box);
        ui::TooltipContent tip;
        tip.title = nation->name;
        tip.text = pv.ruler.empty() ? std::string("Il sovrano non è documentato.") : pv.ruler;
        tip.consequence = "Un clic apre il pannello dello Stato.";
        c.tooltip("hud.identity", std::move(tip));
        const std::string player = pv.player;
        if (in.triggered()) open_nation_panel(player, "Panoramica");
        hud_report_.identity = player;
        x = box.x + box.w + t.size("space.4");
    } else {
        const ui::Rect box{x, 5, std::min(max_identity, 260.0f), bar.h - 10};
        (void)c.interact("hud.identity", box, true, false);
        c.icon("hud.observer", ui::Rect{x, (bar.h - 20) * 0.5f, 20, 20}, t.color("text.secondary"));
        const float lh = c.line_height(ui::Face::UiBold, body), rh = c.line_height(ui::Face::Ui, small);
        const float top = (bar.h - lh - rh) * 0.5f;
        c.text(ui::Face::UiBold, body, campaign ? "Osservatore" : "Nessuna campagna", x + 28, c.centred_baseline(ui::Face::UiBold, body, top, lh), t.color("text.primary"));
        c.text(ui::Face::Ui, small, campaign ? "Nessuno Stato governato" : "Torna al menu per iniziarne una", x + 28,
               c.centred_baseline(ui::Face::Ui, small, top + lh, rh), t.color("text.secondary"));
        ui::TooltipContent tip;
        tip.title = campaign ? "Modalità osservatore" : "Nessuna campagna";
        tip.text = campaign ? "Il mondo procede senza uno Stato governato: gli indicatori e le schede dello Stato non ci sono; registro e messaggi sì."
                            : "Nessuna campagna è in corso.";
        c.tooltip("hud.identity", std::move(tip));
        hud_report_.identity = campaign ? "observer" : "none";
        x = box.x + box.w + t.size("space.4");
    }
    c.fill(ui::Rect{x - t.size("space.2"), 12, 1, bar.h - 24}, t.color("line.subtle"));
    if (!nation || !sim_) return;

    // --- middle: the indicators, real values only; what does not fit goes into «Altro (N)» ---
    const auto indicators = game::strategic_indicators(sim_->state(), economy_rules_ ? &*economy_rules_ : nullptr, pv.player);
    const float icon = t.size("icon.md"), value_size = body, delta_size = small;
    std::vector<std::size_t> inline_items, overflow_items;
    std::vector<float> widths;
    std::vector<std::size_t> candidates;
    for (std::size_t i = 0; i < indicators.size(); ++i) {
        if (chrome_.compact && secondary(indicators[i].icon)) {
            overflow_items.push_back(i);
            continue;
        }
        const game::Indicator& ind = indicators[i];
        float w = icon + t.size("space.2") + c.text_width(ui::Face::UiBold, value_size, ind.value, true);
        if (!ind.delta.empty()) w += t.size("space.1") + c.text_width(ui::Face::Ui, delta_size, ind.delta, true);
        widths.push_back(w + 2 * t.size("space.2"));
        candidates.push_back(i);
    }
    const float more_w = ctrl + c.text_width(ui::Face::UiBold, small, "Altro (6)") + t.size("space.3");
    const float avail = right_limit - x - (overflow_items.empty() ? 0.0f : more_w + t.size("space.2"));
    const game::FitResult fit = game::fit_items(widths, t.size("space.2"), avail, overflow_items.empty() ? more_w : 0.0f);
    for (int k = 0; k < static_cast<int>(candidates.size()); ++k) {
        if (k < fit.shown) inline_items.push_back(candidates[static_cast<std::size_t>(k)]);
        else overflow_items.push_back(candidates[static_cast<std::size_t>(k)]);
    }
    std::sort(overflow_items.begin(), overflow_items.end());
    for (const std::size_t i : inline_items) hud_report_.inline_indicators.push_back(std::string(indicator_name(indicators[i].icon)) + " " + indicators[i].value);
    for (const std::size_t i : overflow_items) hud_report_.overflow_indicators.push_back(std::string(indicator_name(indicators[i].icon)) + " " + indicators[i].value);
    const std::vector<std::string>& tabs = pv.tabs;
    const auto has_tab = [&](const std::string& tab) { return std::find(tabs.begin(), tabs.end(), tab) != tabs.end(); };
    const auto indicator_tip = [&](const game::Indicator& ind) {
        ui::TooltipContent tip;
        tip.title = ind.title;
        tip.text = ind.tooltip;
        const std::string tab = indicator_tab(ind.icon);
        if (has_tab(tab)) tip.consequence = "Un clic apre la scheda «" + tab + "» del tuo Stato.";
        else tip.reason = "Il pannello del tuo Stato non ha la scheda «" + tab + "».";
        return tip;
    };
    for (std::size_t n = 0; n < inline_items.size(); ++n) {
        const game::Indicator& ind = indicators[inline_items[n]];
        const float w = widths[n];
        const std::string id = std::string("hud.ind.") + indicator_icon(ind.icon);
        const ui::Rect box{x, cy, w, ctrl};
        const std::string tab = indicator_tab(ind.icon);
        const ui::Interaction in = c.interact(id, box, has_tab(tab), true);
        if (in.hovered) c.fill(box, t.color("surface.raised"), t.size("radius.control"));
        float ix = x + t.size("space.2");
        c.icon(indicator_icon(ind.icon), ui::Rect{ix, cy + (ctrl - icon) * 0.5f, icon, icon}, t.color(ind.icon == game::IndicatorIcon::Wars && ind.value != "0" ? "status.danger" : "text.gold"));
        ix += icon + t.size("space.2");
        ix += c.text_width(ui::Face::UiBold, value_size, ind.value, true);
        c.text(ui::Face::UiBold, value_size, ind.value, ix - c.text_width(ui::Face::UiBold, value_size, ind.value, true), c.centred_baseline(ui::Face::UiBold, value_size, cy, ctrl),
               t.color("text.primary"), true);
        if (!ind.delta.empty())
            c.text(ui::Face::Ui, delta_size, ind.delta, ix + t.size("space.1"), c.centred_baseline(ui::Face::Ui, value_size, cy, ctrl),
                   t.color(ind.trend > 0 ? "status.success" : ind.trend < 0 ? "status.danger" : "text.secondary"), true);
        ui::focus_ring(c, id, box);
        c.tooltip(id, indicator_tip(ind));
        if (in.triggered()) open_player_panel(tab);
        x += w + t.size("space.2");
    }
    if (overflow_items.empty()) return;
    // «Altro (N)»: the indicators that do not fit, in a menu; nothing disappears.
    const std::string more_label = "Altro (" + std::to_string(overflow_items.size()) + ")";
    const ui::Rect more{x, cy, ctrl + c.text_width(ui::Face::UiBold, small, more_label) + t.size("space.2"), ctrl};
    const bool open = c.menu_open("hud.more");
    const ui::Interaction in = c.interact("hud.more", more, true, true);
    c.fill(more, t.color(open ? "surface.raised" : in.hovered ? "surface.secondary" : "surface.primary"), t.size("radius.control"));
    c.frame(more, 1, t.color("line.subtle"), t.size("radius.control"));
    c.icon("hud.more", ui::Rect{more.x + 4, cy + (ctrl - icon) * 0.5f, icon, icon}, t.color("text.secondary"));
    c.text(ui::Face::UiBold, small, more_label, more.x + 4 + icon + 4, c.centred_baseline(ui::Face::UiBold, small, cy, ctrl), t.color("text.secondary"));
    ui::focus_ring(c, "hud.more", more);
    ui::TooltipContent tip;
    tip.title = "Altri indicatori";
    for (const std::size_t i : overflow_items)
        tip.rows.push_back(std::string(indicator_name(indicators[i].icon)) + ": " + indicators[i].value + (indicators[i].delta.empty() ? "" : " " + indicators[i].delta));
    c.tooltip("hud.more", std::move(tip));
    if (in.triggered()) {
        if (open) c.close_menu();
        else c.open_menu("hud.more");
    }
    if (!c.menu_open("hud.more")) return;
    // The menu: one row per indicator, with its icon, value and the tab it opens.
    c.set_layer(ui::Layer::Overlay);
    const float row = t.size("control.standard"), mw = 300;
    const ui::Rect menu{std::min(more.x, bar.w - mw - pad), bar.h + 2, mw, row * static_cast<float>(overflow_items.size()) + 2 * t.size("space.1")};
    c.block("hud.more.menu", menu);
    c.fill(menu, t.color("surface.primary"), t.size("radius.control"));
    c.frame(menu, 1, t.color("accent.gold"), t.size("radius.control"));
    float y = menu.y + t.size("space.1");
    for (const std::size_t i : overflow_items) {
        const game::Indicator& ind = indicators[i];
        const std::string id = std::string("hud.more.") + indicator_icon(ind.icon);
        const std::string tab = indicator_tab(ind.icon);
        const ui::Rect r{menu.x + 2, y, menu.w - 4, row};
        const ui::Interaction ri = c.interact(id, r, has_tab(tab), true);
        if (ri.hovered) c.fill(r, t.color("surface.raised"));
        c.icon(indicator_icon(ind.icon), ui::Rect{r.x + t.size("space.2"), r.y + (row - icon) * 0.5f, icon, icon}, t.color("text.gold"));
        c.text(ui::Face::Ui, t.size("font.sm"), indicator_name(ind.icon), r.x + t.size("space.2") + icon + t.size("space.3"), c.centred_baseline(ui::Face::Ui, t.size("font.sm"), r.y, row),
               t.color("text.secondary"));
        const std::string value = ind.value + (ind.delta.empty() ? "" : "  " + ind.delta);
        c.text(ui::Face::UiBold, body, value, r.x + r.w - t.size("space.3") - c.text_width(ui::Face::UiBold, body, value, true), c.centred_baseline(ui::Face::UiBold, body, r.y, row),
               t.color("text.primary"), true);
        ui::focus_ring(c, id, r);
        c.tooltip(id, indicator_tip(ind));
        if (ri.triggered()) {
            c.close_menu();
            open_player_panel(tab);
        }
        y += row;
    }
    c.set_layer(ui::Layer::Hud);
}

void Application::draw_navigation() {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const ui::Rect rail = rect_of(chrome_.rail);
    c.block("hud.rail", rail);
    c.fill(rail, t.color("surface.primary"));
    c.fill(ui::Rect{rail.x + rail.w - 1, rail.y, 1, rail.h}, t.color("line.subtle"));
    struct Entry {
        const char* icon;
        const char* tab;    // panel tab, or "" for the journal
        const char* title;
        const char* text;
        const char* missing;  // why a state may not have the tab
    };
    static const Entry entries[kRailButtons] = {
        {"nav.government", "Governo", "Governo", "Forma di governo e Stato superiore del tuo Stato.", "lo scenario non documenta il governo di questo Stato"},
        {"nav.society", "Società", "Società", "Religione, cultura e lingue della corte.", "lo scenario non registra religione, cultura o lingue di questo Stato"},
        {"nav.economy", "Economia", "Economia", "Conti del mese, tasse, prestiti, investimenti e reclutamento.", "le regole economiche non sono caricate"},
        {"nav.war", "Guerra", "Guerra ed eserciti", "Guerre in corso, province occupate, dichiarazioni e paci.", "le regole militari non sono caricate"},
        {"nav.diplomacy", "Diplomazia", "Diplomazia", "Alleanze, patti, rivalità e proposte.", "lo scenario non registra rapporti politici per questo Stato"},
        {"nav.journal", "", "Registro", "Gli avvenimenti dello Stato e del mondo, dal più recente.", ""},
        {"nav.chronicle", "@chronicle", "Cronologia", "La memoria storica del mondo: eventi, guerre, trattati, filtri e mappa a una data.", ""},
    };
    const PlayerView& pv = player_view();
    const bool observer = pv.player.empty();
    const bool campaign = sim_.has_value();
    const auto entry_state = [&](const Entry& e, bool& enabled, std::string& reason, bool& active) {
        const bool journal = e.tab[0] == '\0' || e.tab[0] == '@';  // ED-3.7: the chronicle, like the journal, needs no state
        active = e.tab[0] == '@' ? chronicle_open_ : journal ? journal_open_ : (state_.open && state_.owner == pv.player && card_tab_title_ == e.tab);
        enabled = true;
        if (!campaign) {
            enabled = false;
            reason = "Nessuna campagna in corso.";
        } else if (!journal && observer) {
            enabled = false;
            reason = "Sei in modalità osservatore: nessuno Stato governato.";
        } else if (!journal && std::find(pv.tabs.begin(), pv.tabs.end(), e.tab) == pv.tabs.end()) {
            enabled = false;
            reason = std::string("Il pannello del tuo Stato non ha questa scheda: ") + e.missing + ".";
        }
    };
    const auto run = [this](const Entry& e, bool active) {
        if (e.tab[0] == '\0') journal_open_ = !journal_open_;
        else if (e.tab[0] == '@') run_command("ui.chronicle");
        else if (active) close_state_card();
        else {
            player_view(true);  // the tabs as they are now
            open_player_panel(e.tab);
        }
    };
    for (std::size_t i = 0; i < chrome_.rail_buttons.size() && i < std::size(entries); ++i) {
        const Entry& e = entries[i];
        bool enabled = true, active = false;
        std::string reason;
        entry_state(e, enabled, reason, active);
        const ui::Rect r = rect_of(chrome_.rail_buttons[i]);
        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        o.enabled = enabled;
        o.reason = reason;
        o.selected = active;
        o.description = e.text;
        o.consequence = active ? "Un clic chiude il pannello." : std::string();
        if (e.tab[0] == '\0') o.command = "ui.journal";
        if (e.tab[0] == '@') o.command = "ui.chronicle";
        const std::string id = std::string("hud.nav.") + (e.tab[0] == '\0' ? "registro" : e.tab[0] == '@' ? "cronologia" : e.tab);
        if (active) c.fill(ui::Rect{0, r.y + 4, 3, r.h - 8}, t.color("accent.gold"));  // the open one, also without colour: a mark at the edge
        if (ui::icon_button(c, id, e.icon, r, o)) run(e, active);
        hud_report_.rail.push_back(std::string(e.title) + (enabled ? (active ? ": open" : ": on") : ": off (" + reason + ")"));
    }
    for (std::size_t i = chrome_.rail_buttons.size(); i < std::size(entries); ++i) hud_report_.rail.push_back(std::string(entries[i].title) + ": in «Altro»");
    if (chrome_.rail_overflow <= 0) return;
    // The entries the column cannot hold (a short window at a large scale): an «Altro» menu, never dropped.
    const ui::Rect more = rect_of(chrome_.rail_more);
    ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
    o.description = std::to_string(chrome_.rail_overflow) + (chrome_.rail_overflow == 1 ? " voce non entra nella colonna." : " voci non entrano nella colonna.");
    o.selected = c.menu_open("hud.navmore");
    if (ui::icon_button(c, "hud.navmore", "nav.overflow", more, o)) {
        if (c.menu_open("hud.navmore")) c.close_menu();
        else c.open_menu("hud.navmore");
    }
    if (!c.menu_open("hud.navmore")) return;
    c.set_layer(ui::Layer::Overlay);
    const float row = t.size("control.standard"), mw = 220;
    const std::size_t first = chrome_.rail_buttons.size();
    const ui::Rect menu{more.x + more.w + 8, more.y, mw, row * static_cast<float>(kRailButtons - static_cast<int>(first)) + 8};
    c.block("hud.navmore.menu", menu);
    c.fill(menu, t.color("surface.primary"), t.size("radius.control"));
    c.frame(menu, 1, t.color("accent.gold"), t.size("radius.control"));
    float y = menu.y + 4;
    for (std::size_t i = first; i < std::size(entries); ++i) {
        const Entry& e = entries[i];
        bool enabled = true, active = false;
        std::string reason;
        entry_state(e, enabled, reason, active);
        ui::ButtonOptions mo = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        mo.enabled = enabled;
        mo.reason = reason;
        mo.selected = active;
        mo.icon = e.icon;
        mo.description = e.text;
        if (ui::button(c, std::string("hud.navmore.") + e.title, e.title, ui::Rect{menu.x + 4, y, menu.w - 8, row}, mo)) {
            c.close_menu();
            run(e, active);
        }
        y += row;
    }
    c.set_layer(ui::Layer::Hud);
}

void Application::minimap_jump(float x, float y) {
    game::MinimapGeometry g{hud_.minimap, projection_->world_width(), projection_->min_y(), projection_->max_y()};
    camera_->set_center(g.to_world(std::clamp(x, hud_.minimap.x0, hud_.minimap.x1), std::clamp(y, hud_.minimap.y0, hud_.minimap.y1)));
}

void Application::draw_minimap_chrome() {
    if (!projection_) return;
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const float s = c.scale();
    const ui::Rect frame = rect_of(chrome_.minimap_frame);
    c.block("hud.minimap", frame);
    // A dark green surface with a thin gold rule: the minimap is a tool, not an ornament.
    c.fill(frame, t.color("surface.primary"), t.size("radius.control"));
    c.frame(frame, 1, t.color("accent.gold", 0.8f), t.size("radius.control"));
    const ui::Rect m = rect_of(chrome_.minimap);
    if (minimap_texture_ != 0) c.image(minimap_texture_, m);
    else c.fill(m, t.color("surface.sunken"));
    c.frame(m, 1, t.color("line.subtle"));
    // Press and drag: the view follows the pointer (router, phase 2.5; the old native path is gone).
    const ui::Interaction in = c.interact("hud.minimap.map", m, true, false);
    if (c.dragging("hud.minimap.map")) {
        minimap_drag_ = true;
        minimap_jump(c.mouse_x() * s, c.mouse_y() * s);
    } else {
        minimap_drag_ = false;
        // A click whose press and release came between two frames: the view goes where it was released.
        if (in.clicked) minimap_jump(c.mouse_x() * s, c.mouse_y() * s);
    }
    if (in.hovered && !c.mouse_down()) {
        ui::TooltipContent tip;
        tip.title = "Minimappa";
        tip.text = "Il mondo intero; il riquadro è la vista della mappa.";
        tip.consequence = "Clic o trascinamento: sposta la vista.";
        c.tooltip("hud.minimap.map", std::move(tip));
    }
    // The view of the main map, split in two where it crosses the date line.
    game::MinimapGeometry g{hud_.minimap, projection_->world_width(), projection_->min_y(), projection_->max_y()};
    c.push_clip(m);
    for (const game::ScreenBox& v : g.view(camera_->left(), camera_->right(), camera_->bottom(), camera_->top())) {
        const ui::Rect r{v.x0 / s, v.y0 / s, std::max((v.x1 - v.x0) / s, 3.0f), std::max((v.y1 - v.y0) / s, 3.0f)};
        c.frame(ui::Rect{r.x - 1, r.y - 1, r.w + 2, r.h + 2}, 1, ui::Rgba{11, 17, 14, 200});
        c.frame(r, 1.5f, t.color("text.gold"));
    }
    c.pop_clip();
    // Controls: layers and views (the map modes are in the selector, draw_map_lens).
    const bool political_mode = mode_ == render::MapMode::Political, physical_mode = mode_ == render::MapMode::Physical;
    const bool legend_on = political_mode ? show_legend_ : !physical_mode && show_mode_legend_;
    struct Control {
        const char* id;
        const char* icon;
        bool active;
        bool enabled;
        const char* text;
        const char* reason;
        const char* command;
    };
    const Control controls[kMinimapControls] = {
        {"hud.minimap.emblems", "minimap.emblems", show_emblems_, true, "Mostra o nasconde gli stemmi sulla mappa.", "", "map.emblems"},
        {"hud.minimap.legend", "minimap.legend", legend_on, !physical_mode,
         political_mode ? "Colori, capitali, occupazioni." : "Classi e colori della mappa mostrata.",
         "La mappa fisica non ha una legenda: i colori sono quelli del terreno.", ""},
        {"hud.minimap.world", "minimap.world", false, true, "Inquadra il mondo intero.", "", "map.world"},
        {"hud.minimap.help", "minimap.help", show_help_, true, "Tasti e mouse.", "", "ui.help"},
        {"hud.layers", "minimap.map", c.menu_open("hud.layers"), true, "Livelli della mappa: confini delle province, occupazioni, stemmi, fiumi.", "", ""},
    };
    for (std::size_t i = 0; i < chrome_.minimap_controls.size() && i < std::size(controls); ++i) {
        const Control& k = controls[i];
        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        o.selected = k.active;
        o.enabled = k.enabled;
        o.reason = k.reason;
        o.description = k.text;
        o.command = k.command;
        if (!ui::icon_button(c, k.id, k.icon, rect_of(chrome_.minimap_controls[i]), o)) continue;
        switch (i) {
            case 0: show_emblems_ = !show_emblems_; break;
            case 1:
                if (political_mode) show_legend_ = !show_legend_;
                else show_mode_legend_ = !show_mode_legend_;
                break;
            case 2: camera_->fit_world(); break;
            case 3: show_help_ = !show_help_; break;
            default:
                if (c.menu_open("hud.layers")) c.close_menu();
                else c.open_menu("hud.layers");
                break;
        }
    }
    if (!c.menu_open("hud.layers") || chrome_.minimap_controls.size() < std::size(controls)) return;
    // Phase 2.6, «Livelli»: the layers the player can hide, each a switch that says its state, with its key.
    struct Layer {
        const char* id;
        const char* label;
        bool* value;
        const char* command;
    };
    const Layer layers[] = {
        {"hud.layers.provinces", "Confini delle province", &show_province_borders_, "map.province_borders"},
        {"hud.layers.occupation", "Occupazioni", &show_occupation_, "map.occupation"},
        {"hud.layers.emblems", "Stemmi", &show_emblems_, "map.emblems"},
        {"hud.layers.rivers", "Fiumi", &show_rivers_, "map.rivers"},
    };
    c.set_layer(ui::Layer::Overlay);
    const float row = t.size("control.standard"), pad = t.size("space.3"), mw = 300;
    const float mh = row * static_cast<float>(std::size(layers)) + 2 * pad + c.line_height(ui::Face::UiBold, t.size("font.sm"));
    const ui::Rect menu{chrome_.minimap_frame.x0, std::max(chrome_.top_bar.y1 + 4, chrome_.minimap_frame.y0 - mh - 6), mw, mh};
    c.block("hud.layers.menu", menu);
    c.fill(menu, t.color("surface.primary"), t.size("radius.panel"));
    c.frame(menu, 1, t.color("accent.gold"), t.size("radius.panel"));
    c.text(ui::Face::UiBold, t.size("font.sm"), "Livelli della mappa", menu.x + pad,
           c.centred_baseline(ui::Face::UiBold, t.size("font.sm"), menu.y + pad * 0.5f, c.line_height(ui::Face::UiBold, t.size("font.sm"))), t.color("text.gold"));
    float y = menu.y + pad * 0.5f + c.line_height(ui::Face::UiBold, t.size("font.sm")) + pad * 0.5f;
    for (const Layer& l : layers) {
        const std::string keys = shortcuts_.keys_label(l.command);
        const std::string text = std::string(l.label) + (keys.empty() ? "" : "  (" + keys + ")");
        c.text(ui::Face::Ui, t.size("font.md"), text, menu.x + pad, c.centred_baseline(ui::Face::Ui, t.size("font.md"), y, row), t.color("text.primary"));
        const float tw = 120;
        (void)ui::toggle(c, l.id, ui::Rect{menu.x + menu.w - pad - tw, y + 4, tw, row - 8}, *l.value);
        y += row;
    }
    c.set_layer(ui::Layer::Hud);
}

// --- messages and toasts -------------------------------------------------------------------

void Application::toggle_messages() {
    if (!ui_ || !sim_) return;
    if (ui_->menu_open("hud.messages")) ui_->close_menu();
    else ui_->open_menu("hud.messages");
}

void Application::toast(const std::string& text, ui::ToastSeverity severity, const std::string& action, const std::string& action_label) {
    if (text.empty()) return;
    // Phase 2.10: the names of the provinces, not their ids (the message in the inbox keeps the original text).
    toasts_.push(ui::ToastSpec{place_names_.humanize(text), severity, action, action_label, 0}, static_cast<double>(SDL_GetTicksNS()) / 1e9);
}

void Application::run_hud_action(const std::string& action) {
    if (action == "messages") {
        if (ui_ && !ui_->menu_open("hud.messages")) toggle_messages();
    } else if (action == "journal") {
        journal_open_ = true;
    }
}

void Application::draw_messages() {
    messages_cpu_ms_ = 0;
    messages_open_ = ui_ && ui_->menu_open("hud.messages");
    if (!messages_open_ || !sim_) return;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const ui::Layer was = c.layer();
    c.set_layer(ui::Layer::Overlay);
    const auto anchor = c.box("hud.messages");
    const ui::Rect vp = c.viewport();
    const float w = std::min(400.0f, vp.w - 24), pad = t.size("space.3");
    const float x = std::clamp(anchor ? anchor->x + anchor->w - w : vp.w - w - 12, 12.0f, vp.w - w - 12);
    const float y = chrome_.top_bar.y1 + 4;
    const std::vector<const game::Message*> recent = inbox_.recent(12);
    const float small = t.size("font.xs"), text_size = t.size("font.sm");
    const float lh = c.line_height(ui::Face::Ui, text_size), dh = c.line_height(ui::Face::UiBold, small);
    const float head = t.size("control.standard") + pad, foot = t.size("control.standard") + pad;
    // Rows: the date line, then up to two lines of text.
    std::vector<std::vector<std::string>> lines;
    float rows_h = 0;
    for (const game::Message* m : recent) {
        auto l = c.wrap(ui::Face::Ui, text_size, place_names_.humanize(m->notice.text), w - 2 * pad - 14);  // phase 2.10: names
        if (l.size() > 2) {
            l.resize(2);
            l[1] = c.ellipsize(ui::Face::Ui, text_size, l[1] + " …", w - 2 * pad - 14);
        }
        rows_h += dh + lh * static_cast<float>(std::max<std::size_t>(1, l.size())) + t.size("space.2") * 2;
        lines.push_back(std::move(l));
    }
    if (recent.empty()) rows_h = lh * 2;
    const float max_h = vp.h - y - 16;
    const float h = std::min(max_h, head + rows_h + foot);
    const ui::Rect box{x, y, w, h};
    c.block("hud.messages.panel", box);
    c.fill(box, t.color("surface.primary"), t.size("radius.panel"));
    c.frame(box, 1, t.color("accent.gold"), t.size("radius.panel"));
    // Header: the title, how many are unread, mark all.
    const int unread = inbox_.unread();
    c.text(ui::Face::UiBold, t.size("font.lg"), "Messaggi", x + pad, c.centred_baseline(ui::Face::UiBold, t.size("font.lg"), y + pad * 0.5f, t.size("control.standard")),
           t.color("text.gold"));
    const std::string count = unread == 0 ? std::string("tutti letti") : std::to_string(unread) + (unread == 1 ? " non letto" : " non letti");
    c.text(ui::Face::Ui, small, count, x + pad + c.text_width(ui::Face::UiBold, t.size("font.lg"), "Messaggi") + t.size("space.3"),
           c.centred_baseline(ui::Face::UiBold, t.size("font.lg"), y + pad * 0.5f, t.size("control.standard")), t.color("text.secondary"));
    {
        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        o.enabled = unread > 0;
        o.reason = "Nessun messaggio da segnare.";
        o.description = "Segna come letti tutti i messaggi di questa sessione.";
        const float bw = c.text_width(ui::Face::UiBold, t.size("font.sm"), "Segna tutti letti") + 2 * t.size("space.3");
        if (ui::button(c, "hud.messages.all", "Segna tutti letti", ui::Rect{x + w - pad - bw, y + pad * 0.5f + 4, bw, t.size("control.compact")}, o)) inbox_.mark_all_read();
    }
    c.fill(ui::Rect{x + pad, y + head - 1, w - 2 * pad, 1}, t.color("line.subtle"));
    // The list: newest first; unread ones have a mark and bold dates (not only colour).
    const ui::Rect list{x, y + head, w, h - head - foot};
    const ui::Scroll scroll = ui::begin_scroll(c, "hud.messages.list", list, rows_h);
    float ry = scroll.view.y - scroll.offset;
    if (recent.empty()) {
        c.text(ui::Face::Ui, text_size, "Ancora nessun messaggio.", x + pad, c.centred_baseline(ui::Face::Ui, text_size, ry + 4, lh), t.color("text.secondary"));
    }
    for (std::size_t i = 0; i < recent.size(); ++i) {
        const game::Message& m = *recent[i];
        const float rh = dh + lh * static_cast<float>(std::max<std::size_t>(1, lines[i].size())) + t.size("space.2") * 2;
        const ui::Rect r{scroll.view.x, ry, scroll.view.w, rh};
        if (ry + rh >= scroll.view.y && ry <= scroll.view.y + scroll.view.h) {
            const std::string id = "hud.messages.row." + std::to_string(i);
            const ui::Interaction in = c.interact(id, r, true, true);
            if (in.hovered) c.fill(r, t.color("surface.raised"));
            const float tx = r.x + pad + 14;
            float ty = r.y + t.size("space.2");
            if (!m.read) c.fill(ui::Rect{r.x + pad, ty + dh * 0.5f - 3, 6, 6}, t.color("text.gold"));  // unread
            if (m.notice.warning) c.icon("status.warning", ui::Rect{r.x + r.w - pad - 16, ty, 16, 16}, t.color("status.warning"));
            std::string when = sim::format_it(sim::from_serial(m.notice.day));
            if (!m.read) when += " · nuovo";
            if (m.notice.warning) when += " · avviso";
            c.text(m.read ? ui::Face::Ui : ui::Face::UiBold, small, when, tx, c.centred_baseline(ui::Face::UiBold, small, ty, dh),
                   t.color(m.notice.warning ? "status.warning" : "text.secondary"));
            ty += dh;
            for (const std::string& l : lines[i]) {
                c.text(ui::Face::Ui, text_size, l, tx, c.centred_baseline(ui::Face::Ui, text_size, ty, lh), t.color(m.read ? "text.secondary" : "text.primary"));
                ty += lh;
            }
            ui::focus_ring(c, id, r);
            ui::TooltipContent tip;
            tip.title = when;
            tip.text = place_names_.humanize(m.notice.text);
            tip.consequence = m.read ? std::string("Già letto.") : std::string("Un clic lo segna come letto.");
            c.tooltip(id, std::move(tip));
            if (in.triggered()) inbox_.mark_read(m.key);
        }
        ry += rh;
    }
    ui::end_scroll(c, scroll);
    // Footer: the whole story is in the journal.
    c.fill(ui::Rect{x + pad, y + h - foot, w - 2 * pad, 1}, t.color("line.subtle"));
    {
        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Secondary);
        o.command = "ui.journal";
        o.description = "Il registro della campagna, con gli avvenimenti dello Stato e del mondo.";
        o.icon = "nav.journal";
        const float bw = std::min(w - 2 * pad, 220.0f);
        if (ui::button(c, "hud.messages.journal", "Apri il registro", ui::Rect{x + pad, y + h - foot + pad * 0.5f, bw, t.size("control.compact")}, o)) {
            journal_open_ = true;
            c.close_menu();
        }
    }
    c.set_layer(was);
    messages_cpu_ms_ = static_cast<double>(SDL_GetPerformanceCounter() - t0) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
}

void Application::draw_toast_area() {
    if (!ui_) return;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    ui::Context& c = *ui_;
    const ui::Rect vp = c.viewport();
    toasts_.set_limit(vp.h < 600 ? 2 : ui::ToastQueue::kVisible);  // a short window keeps room for the map
    toasts_.update(c.now(), animations_);
    // Bottom centre of the free map: between the minimap and the national panel (or the window's edge).
    float left = chrome_.minimap_frame.x1 + 12;
    for (const game::ScreenBox& b : {journal_box_, army_box_, war_box_})  // phase 2.8: clear of the left column
        if (b.x1 > b.x0) left = std::max(left, b.x1 / c.scale() + 12);
    float right = card_drawn_ ? card_box_.x0 / c.scale() - 12 : vp.w - 110;  // the compass stands at the bottom right
    if (province_on_right_ && province_box_.x1 > province_box_.x0) right = std::min(right, province_box_.x0 / c.scale() - 12);
    const float width = std::clamp(right - left, 240.0f, 420.0f);
    const float centre = std::clamp((left + right) * 0.5f, left + width * 0.5f, std::max(left + width * 0.5f, right - width * 0.5f));
    const std::string action = ui::draw_toasts(c, toasts_, centre, vp.h - 16, width);
    if (!action.empty()) run_hud_action(action);
    toasts_cpu_ms_ = static_cast<double>(SDL_GetPerformanceCounter() - t0) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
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
    const std::optional<std::uint32_t> at = nation_province(tag);
    if (!at) {
        // ED-3.9: also a state that lost its land in play (exile, dissolution), not only one without land in the scenario.
        toast(n->name + ": nessuna provincia, il pannello nazionale non può ancora mostrare uno Stato senza territorio.", ui::ToastSeverity::Warning);
        return;
    }
    state_.province = at;
    state_.owner = tag;
    state_.open = true;
    state_.tab = 0;
    card_tab_request_ = tab;
    reset_card_scroll();
    update_state_highlight();
}

// The panel shows a state through one of its provinces: the capital if it holds it, otherwise the first it holds.
std::optional<std::uint32_t> Application::nation_province(const std::string& tag) const {
    const world::Nation* n = campaign_ && world_ ? campaign_->nation(tag) : nullptr;
    if (!n) return std::nullopt;
    const auto index_of = [&](const std::string& id) -> std::optional<std::uint32_t> {
        if (const world::ProvinceRecord* p = world_->province(id)) return static_cast<std::uint32_t>(p - world_->provinces.data());
        return std::nullopt;
    };
    if (const world::ProvinceState* cap = campaign_->state(n->capital); cap && cap->owner == tag)
        if (auto at = index_of(n->capital)) return at;
    for (const auto& [id, st] : campaign_->provinces)
        if (st.owner == tag)
            if (auto at = index_of(id)) return at;
    return std::nullopt;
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

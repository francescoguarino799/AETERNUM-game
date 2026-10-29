// Political map (mode 2) for campaigns built from data/history (docs/history.md,
// docs/political-map.md): the legend of attribution states, capital markers,
// the state card of the selected province and the in-place update of colours
// and borders when a holder changes. Only shows what the campaign says.

#include <algorithm>
#include <cctype>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "app/application.hpp"
#include "game/cartography.hpp"
#include "game/map_query.hpp"
#include "game/politics.hpp"

namespace aeternum::app {

namespace {

// As the other panels (application.cpp, atlas_ui.cpp).
constexpr render::Rgba kPanel{20, 24, 26, 205};
constexpr render::Rgba kText{236, 230, 214, 255};
constexpr render::Rgba kTextDim{176, 172, 160, 255};
constexpr render::Rgba kCapital{36, 26, 18, 235};
constexpr render::Rgba kCapitalRim{240, 228, 196, 230};
constexpr render::Rgba kCapitalLost{150, 40, 32, 235};

render::Rgba to_render(const game::Rgba& c) { return {c[0], c[1], c[2], c[3]}; }

}  // namespace

void Application::draw_political_legend() {
    legend_box_ = {0, 0, 0, 0};
    if (!campaign_) return;
    const float pad = 8.0f * pixel_scale_;
    const float box_w = 18.0f * pixel_scale_;
    std::size_t held = 0, uncertain = 0, none = 0;
    for (const auto& [id, state] : campaign_->provinces) {
        if (state.owner.empty()) ++none;
        else if (state.attribution == "uncertain") ++uncertain;
        else ++held;
    }
    // Sample colours from the real function, so the legend cannot drift from the map.
    world::Campaign sample;
    world::Nation probe;
    probe.tag = "AAA";
    probe.color = {120, 104, 140};
    sample.nations.push_back(probe);
    auto swatch = [&](const char* owner, const char* attribution) {
        world::ProvinceState st;
        st.owner = owner;
        st.attribution = attribution;
        return to_render(game::political_color(sample, st));
    };
    struct Entry {
        render::Rgba color;
        std::string label;
    };
    const std::vector<Entry> entries = {
        {swatch("AAA", "attributed"), "entità documentata (colore proprio)"},
        {swatch("AAA", "uncertain"), "attribuzione incerta (colore schiarito)"},
        {swatch("", "no_polity_identified"), "popoli senza Stato nel modello"},
        {swatch("", "contested_frontier"), "frontiera contesa"},
        {swatch("", "uninhabited"), "disabitata"},
    };
    const std::vector<std::string> head = {
        "Mondo al 1º gennaio 1444: " + std::to_string(campaign_->nations.size()) + " entità, tutte in bozza",
        std::to_string(held) + " province attribuite, " + std::to_string(uncertain) + " incerte, " + std::to_string(none) +
            " senza titolare"};
    const std::string capital_label = "capitale (nella provincia, non la città esatta)";
    // Interface font, as the selection panel: the debug font has no accented letters.
    const float size = 13.0f * pixel_scale_;
    const float row_h = 17.0f * pixel_scale_;
    float width = 0;
    for (const std::string& h : head) width = std::max(width, ui_width(h, size));
    for (const Entry& e : entries) width = std::max(width, ui_width(e.label, size) + box_w + pad);
    width = std::max(width, ui_width(capital_label, size) + box_w + pad);
    // Occupation (docs/military.md), in a game: how the hatch and the bar read.
    std::size_t occupied = 0;
    for (const auto& [id, state] : campaign_->provinces) occupied += !state.controller.empty() && state.controller != state.owner ? 1 : 0;
    const bool war_rows = sim_ && scene_ == Scene::Map;
    const std::string occupied_label = "occupata: righe del colore di chi la controlla (" + std::to_string(occupied) + ")";
    const std::string progress_label = "occupazione in corso: barra dei giorni (non ancora occupata)";
    if (war_rows) width = std::max({width, ui_width(occupied_label, size) + box_w + pad, ui_width(progress_label, size) + box_w + pad});
    // Bottom left: the corner the province description used to take (removed in
    // phase 2.7); the right side belongs to the state card.
    const float rows = static_cast<float>(head.size() + entries.size() + 1 + (war_rows ? 2 : 0));
    const float x = hud_.minimap_frame.x0 + pad;
    const float y = hud_.minimap_frame.y0 - 14.0f * pixel_scale_ - pad - row_h * rows;  // above the minimap (toggled under it)
    renderer_->overlay_rect(x - pad, y - pad, width + 2 * pad, row_h * rows + 2 * pad, kPanel);
    for (std::size_t i = 0; i < head.size(); ++i) {
        ui_text(head[i], x, y + row_h * static_cast<float>(i) + size * 0.9f, size, i == 0 ? kText : kTextDim);
    }
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const float row = y + row_h * static_cast<float>(head.size() + i);
        renderer_->overlay_rect(x, row + 3.0f * pixel_scale_, box_w, row_h - 7.0f * pixel_scale_, entries[i].color);
        ui_text(entries[i].label, x + box_w + pad, row + size * 0.9f, size, kTextDim);
    }
    const float row = y + row_h * static_cast<float>(head.size() + entries.size());
    const float cx = x + box_w * 0.5f, cy = row + row_h * 0.45f, r = 4.0f * pixel_scale_, g = 1.5f * pixel_scale_;
    renderer_->overlay_triangle(cx - r - g, cy, cx, cy - r - g, cx + r + g, cy, kCapitalRim);
    renderer_->overlay_triangle(cx - r - g, cy, cx, cy + r + g, cx + r + g, cy, kCapitalRim);
    renderer_->overlay_triangle(cx - r, cy, cx, cy - r, cx + r, cy, kCapital);
    renderer_->overlay_triangle(cx - r, cy, cx, cy + r, cx + r, cy, kCapital);
    ui_text(capital_label, x + box_w + pad, row + size * 0.9f, size, kTextDim);
    if (war_rows) {
        const float ps = pixel_scale_;
        // Hatched swatch: the probe's colour with darker diagonal lines, as the map draws it.
        const float hy = row + row_h, sh = row_h - 7.0f * ps, sy = hy + 3.0f * ps;
        renderer_->overlay_rect(x, sy, box_w, sh, swatch("AAA", "attributed"));
        for (float d = -sh; d < box_w; d += 5.0f * ps) {
            const float x0 = std::max(x, x + d), x1 = std::min(x + box_w, x + d + sh);
            if (x1 <= x0) continue;
            renderer_->overlay_line(x0, sy + sh - (x0 - (x + d)), x1, sy + sh - (x1 - (x + d)), 1.6f * ps, render::Rgba{60, 52, 90, 255});
        }
        ui_text(occupied_label, x + box_w + pad, hy + size * 0.9f, size, kTextDim);
        const float py = hy + row_h;
        renderer_->overlay_rect(x, py + 6.0f * ps, box_w, 4.0f * ps, render::Rgba{60, 50, 38, 230});
        renderer_->overlay_rect(x, py + 6.0f * ps, box_w * 0.5f, 4.0f * ps, render::Rgba{120, 104, 140, 255});
        ui_text(progress_label, x + box_w + pad, py + size * 0.9f, size, kTextDim);
    }
    legend_box_ = {x - pad, y - pad, x + width + pad, y + row_h * rows + pad};
}

void Application::draw_capitals() {
    if (!campaign_) return;
    const double ppd = camera_->pixels_per_unit() / pixel_scale_;
    if (ppd < 14.0) return;  // continental and world views: markers would only be noise
    const float w = static_cast<float>(camera_->viewport_width());
    const float h = static_cast<float>(camera_->viewport_height());
    const double world_px = camera_->world_width() * camera_->pixels_per_unit();
    const float ps = pixel_scale_;
    const float r = (ppd >= 30.0 ? 4.5f : 3.2f) * ps;
    const float g = 1.5f * ps;
    const bool names = ppd >= 30.0 && ui_font_ && ui_font_->loaded();
    struct Placed {
        float x, y;
        const game::CapitalMarker* marker;
    };
    std::vector<Placed> placed;
    for (const game::CapitalMarker& m : capital_markers_) {  // cached, see refresh_state_labels
        geo::Vec2 p = to_screen(m.at);
        while (p.x < 0 && world_px > 0) p.x += world_px;
        while (p.x > w && world_px > 0) p.x -= world_px;
        const float x = static_cast<float>(p.x), y = static_cast<float>(p.y);
        if (x < 0 || x > w || y < 56.0f * ps || y > h) continue;
        const render::Rgba fill = m.held ? kCapital : kCapitalLost;
        renderer_->overlay_triangle(x - r - g, y, x, y - r - g, x + r + g, y, kCapitalRim);
        renderer_->overlay_triangle(x - r - g, y, x, y + r + g, x + r + g, y, kCapitalRim);
        renderer_->overlay_triangle(x - r, y, x, y - r, x + r, y, fill);
        renderer_->overlay_triangle(x - r, y, x, y + r, x + r, y, fill);
        placed.push_back({x, y, &m});
    }
    if (!names) return;
    const float size = 12.0f * ps;
    std::vector<game::ScreenBox> boxes;
    std::vector<double> priority;
    for (const Placed& p : placed) {
        const float tw = ui_font_->measure(p.marker->name, size, 0.3f * ps);
        boxes.push_back({p.x + r + 4.0f * ps, p.y - size * 0.6f, p.x + r + 4.0f * ps + tw, p.y + size * 0.5f});
        // Larger polities first when names compete for space.
        const auto held = provinces_held_.find(p.marker->tag);
        priority.push_back(held == provinces_held_.end() ? 0.0 : static_cast<double>(held->second));
    }
    for (const std::size_t k : game::place_labels(boxes, priority, 4.0f * ps)) {
        // Map and state names were placed first: a capital name never covers them.
        const game::ScreenBox& b = boxes[k];
        if (std::any_of(placed_label_boxes_.begin(), placed_label_boxes_.end(), [&](const game::ScreenBox& o) {
                return b.x0 < o.x1 && b.x1 > o.x0 && b.y0 < o.y1 && b.y1 > o.y0;
            })) {
            continue;
        }
        renderer_->overlay_font_text(*ui_font_, placed[k].marker->name, boxes[k].x0, placed[k].y + size * 0.35f, size, 0.3f * ps,
                                     kCapital, render::Rgba{238, 226, 194, 170});
    }
}

// --- state card (drawn in panel_ui.cpp) ------------------------------------------------------

namespace {

bool inside(const game::ScreenBox& b, float x, float y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }

}  // namespace

// The symbol of a state in a box, outside the card (menu, top bar): the image
// with its own proportions, or the provisional placeholder, a dashed neutral
// frame that cannot be taken for arms nor for a documented reconstruction.
void Application::draw_symbol_box(const game::CardSymbol& symbol, float x, float y, float w, float h, float alpha, render::Rgba line,
                                  bool labels) {
    const float ps = pixel_scale_;
    const EmblemTexture* image = symbol.present ? emblem_texture(symbol.file, true) : nullptr;
    if (image) {
        const heraldry::Fit fit = heraldry::fit_image(image->width, image->height, w, h);
        const float ix = x + (w - fit.width) * 0.5f, iy = y + (h - fit.height) * 0.5f;
        if (symbol.framed) renderer_->overlay_rect(ix - ps, iy - ps, fit.width + 2 * ps, fit.height + 2 * ps, render::Rgba{line.r, line.g, line.b, static_cast<std::uint8_t>(line.a * alpha)});
        renderer_->overlay_image(image->texture, ix, iy, fit.width, fit.height, alpha);
        return;
    }
    const render::Rgba c{line.r, line.g, line.b, static_cast<std::uint8_t>(line.a * alpha)};
    const float dash = std::max(2.0f, std::min(5.0f * ps, w / 6.0f)), t = 1.0f * ps;
    for (float d = 0; d < w; d += dash * 2) {
        const float l = std::min(dash, w - d);
        renderer_->overlay_rect(x + d, y, l, t, c);
        renderer_->overlay_rect(x + d, y + h - t, l, t, c);
    }
    for (float d = 0; d < h; d += dash * 2) {
        const float l = std::min(dash, h - d);
        renderer_->overlay_rect(x, y + d, t, l, c);
        renderer_->overlay_rect(x + w - t, y + d, t, l, c);
    }
    if (labels) {
        const float s1 = std::min(12.0f * ps, h / 5.0f);
        for (const auto& [text, dy] : {std::pair{"simbolo", -2.0f}, std::pair{"provvisorio", 14.0f}})
            ui_text(text, x + (w - ui_width(text, s1)) * 0.5f, y + h * 0.5f + dy * ps * s1 / (12.0f * ps), s1, c);
    }
}

bool Application::on_state_card(float wx, float wy) const {
    return card_drawn_ && inside(card_box_, wx * pixel_scale_, wy * pixel_scale_);
}

void Application::close_state_card() {
    state_ = game::StateSelection{};
    card_drawn_ = false;
    update_state_highlight();
}

void Application::update_state_highlight() {
    if (!renderer_ || !projection_) return;
    if (!political_ || !state_.open || state_.owner.empty()) {
        renderer_->set_territory_highlight({}, {}, *projection_);
        return;
    }
    renderer_->set_territory_highlight(political_->features_of(state_.owner), political_->outline_of(state_.owner), *projection_);
}

bool Application::change_owner(const std::string& province_id, const std::string& tag) {
    if (!campaign_ || !political_) return false;
    const game::PoliticalMap::Change change = political_->set_owner(*campaign_, province_id, tag);
    if (!change.ok) {
        std::cerr << "owner: " << change.error << "\n";
        return false;
    }
    // Only this province's colour and the borders it touches change; the geometry stays as it is.
    if (mode_ == render::MapMode::Political) {
        const game::Rgba c = game::political_color(*campaign_, campaign_->provinces.at(province_id));
        renderer_->set_province_color(change.feature, render::Rgba{c[0], c[1], c[2], c[3]});
    }
    update_borders();
    refresh_state_labels();  // a state may have grown, shrunk or split
    game::refresh_selection(state_, *campaign_, *world_);  // the card follows its province if it was the one changed
    update_state_highlight();
    std::cout << "owner: " << province_id << " " << (change.before.empty() ? "-" : change.before) << " -> "
              << (change.after.empty() ? "-" : change.after) << " (" << change.segments_rechecked
              << " border segments re-examined, " << change.borders_changed << " changed)\n";
    return true;
}

std::vector<std::string> Application::selection_sources() const {
    if (!campaign_ || !has_selection_ || !selection_.province) return {};
    return game::province_sources(*campaign_, world_->provinces[*selection_.province].id);
}

}  // namespace aeternum::app

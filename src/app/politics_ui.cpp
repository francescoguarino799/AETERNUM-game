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
#include "ui/palette.hpp"
#include "sim/territory.hpp"

namespace aeternum::app {

namespace {

// As the other panels (application.cpp, atlas_ui.cpp).
constexpr render::Rgba kCapital{36, 26, 18, 235};
constexpr render::Rgba kCapitalRim{240, 228, 196, 230};
constexpr render::Rgba kCapitalLost{150, 40, 32, 235};

render::Rgba to_render(const game::Rgba& c) { return {c[0], c[1], c[2], c[3]}; }

}  // namespace

void Application::draw_political_legend() {
    legend_box_ = {0, 0, 0, 0};
    if (!campaign_) return;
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
    const auto fill = [](render::Rgba colour) { return [colour](ui::Context& c, const ui::Rect& r) { c.fill(r, colour); }; };
    std::vector<LegendItem> items = {
        {"entità documentata (colore proprio)", fill(swatch("AAA", "attributed"))},
        {"attribuzione incerta (colore schiarito)", fill(swatch("AAA", "uncertain"))},
        {"popoli senza Stato nel modello", fill(swatch("", "no_polity_identified"))},
        {"frontiera contesa", fill(swatch("", "contested_frontier"))},
        {"disabitata", fill(swatch("", "uninhabited"))},
        // The capital as the map draws it (draw_capitals): a dark diamond with a light rim.
        {"capitale (nella provincia, non la città esatta)", [](ui::Context& c, const ui::Rect& r) {
             const float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f, rr = 4.0f, g = 1.5f;
             c.triangle(cx - rr - g, cy, cx, cy - rr - g, cx + rr + g, cy, kCapitalRim);
             c.triangle(cx - rr - g, cy, cx, cy + rr + g, cx + rr + g, cy, kCapitalRim);
             c.triangle(cx - rr, cy, cx, cy - rr, cx + rr, cy, kCapital);
             c.triangle(cx - rr, cy, cx, cy + rr, cx + rr, cy, kCapital);
         }},
    };
    // The date of the game shown (phase 2.4: no fixed date), and the review status of the entities as the data say it.
    std::string when;
    if (sim_) when = sim::format_it(sim_->state().date());
    else if (const auto d = sim::parse_date(campaign_->start_date)) when = sim::format_it(*d);
    else when = campaign_->start_date;
    std::map<std::string, std::size_t> by_status;
    for (const world::Nation& n : campaign_->nations) ++by_status[n.status.empty() ? "unknown" : n.status];
    const std::pair<const char*, const char*> status_names[] = {{"verified", "verificate"},       {"in_review", "in revisione"},
                                                                 {"draft", "in bozza"},           {"needs_revision", "da rivedere"},
                                                                 {"disputed", "contestate"},      {"unknown", "senza stato"}};
    std::string review;
    for (const auto& [key, label] : status_names)
        if (const auto it = by_status.find(key); it != by_status.end() && it->second > 0)
            review += (review.empty() ? "" : ", ") + std::to_string(it->second) + " " + label;
    const std::vector<std::string> head = {
        (sim_ ? "Partita al " : "Scenario al ") + when + ": " + std::to_string(campaign_->nations.size()) + " entità (" + review + ")",
        std::to_string(held) + " province attribuite, " + std::to_string(uncertain) + " incerte, " + std::to_string(none) + " senza titolare"};
    // Occupation (docs/military.md), in a game: how the hatch and the bar read.
    if (sim_ && shell_.scene() == Scene::Map) {
        std::size_t occupied = 0;
        for (const auto& [id, state] : campaign_->provinces) occupied += !state.controller.empty() && state.controller != state.owner ? 1 : 0;
        const render::Rgba base = swatch("AAA", "attributed");
        // Hatched: the probe's colour with darker diagonal lines, as the map draws it.
        items.push_back({"occupata: righe del colore di chi la controlla (" + std::to_string(occupied) + ")", [base](ui::Context& c, const ui::Rect& r) {
                             c.fill(r, base);
                             for (float d = -r.h; d < r.w; d += 5.0f) c.line(r.x + d, r.y + r.h, r.x + d + r.h, r.y, 1.6f, render::Rgba{60, 52, 90, 255});
                         }});
        items.push_back({"occupazione in corso: barra dei giorni (non ancora occupata)", [](ui::Context& c, const ui::Rect& r) {
                             c.fill(ui::Rect{r.x, r.y + r.h * 0.5f - 2, r.w, 4}, render::Rgba{60, 50, 38, 230});
                             c.fill(ui::Rect{r.x, r.y + r.h * 0.5f - 2, r.w * 0.5f, 4}, render::Rgba{120, 104, 140, 255});
                         }});
    }
    draw_legend_surface("legend.political", "Mappa politica", head, items, {}, [this] { show_legend_ = false; });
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
// with its own proportions, or (phase 2.12.1) the provisional mark in the state's
// colour (game::provisional_mark), which cannot be taken for arms nor for a
// documented reconstruction; with `labels`, "simbolo provvisorio" under it. The
// dashed empty frame stays only for a symbol with no nation (no colour to show).
void Application::draw_symbol_box(const game::CardSymbol& symbol, float x, float y, float w, float h, float alpha, render::Rgba line,
                                  bool labels) {
    const float ps = pixel_scale_;
    bool provisional = false;
    const EmblemTexture* image = !symbol.tag.empty() ? state_mark(symbol.tag, true, &provisional) : (symbol.present ? emblem_texture(symbol.file, true) : nullptr);
    if (image && provisional) {
        const float s1 = std::min(12.0f * ps, h / 7.0f);
        const float room = labels ? h - 2.6f * s1 : h;  // the words under the mark
        const heraldry::Fit fit = heraldry::fit_image(image->width, image->height, w, room);
        const float ix = x + (w - fit.width) * 0.5f, iy = y + (room - fit.height) * 0.5f;
        renderer_->overlay_image(image->texture, ix, iy, fit.width, fit.height, alpha);
        if (labels) {
            const render::Rgba c{line.r, line.g, line.b, static_cast<std::uint8_t>(line.a * alpha)};
            const char* text = "simbolo provvisorio";
            ui_text(text, x + (w - ui_width(text, s1)) * 0.5f, iy + fit.height + 1.4f * s1, s1, c);
        }
        return;
    }
    if (image) {
        const heraldry::Fit fit = heraldry::fit_image(image->width, image->height, w, h);
        const float ix = x + (w - fit.width) * 0.5f, iy = y + (h - fit.height) * 0.5f;
        if (symbol.framed) renderer_->overlay_rect(ix - ps, iy - ps, fit.width + 2 * ps, fit.height + 2 * ps, render::Rgba{line.r, line.g, line.b, static_cast<std::uint8_t>(line.a * alpha)});
        if (symbol.plate)  // phase 2.12.2: dark lines on a light plate
            renderer_->overlay_rect(ix, iy, fit.width, fit.height, render::Rgba{game::kSymbolPlate[0], game::kSymbolPlate[1], game::kSymbolPlate[2], static_cast<std::uint8_t>(255 * alpha)});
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
    ++card_revision_;  // phase 2.9: the national panel's model is built again
    if (!campaign_ || !political_) return false;
    // ED-3.5: in a running game the owner changes through the simulation (history, capitals, claims), then the map follows.
    if (sim_ && campaign_ == &sim_->state().campaign && campaign_->state(province_id)) {
        sim::GameState& gs = sim_->state();
        if (!tag.empty()) {
            sim::TransferRequest q;
            q.provinces = {province_id};
            q.to = tag;
            q.kind = "developer";
            q.category = "administrative";
            q.cause = "strumento sviluppatore";
            q.source = "developer";
            if (const sim::TransferResult r = sim::transfer_provinces(gs, q); !r.ok) {
                std::cerr << "owner: " << r.error << "\n";
                return false;
            }
        } else if (const std::string before = campaign_->state(province_id)->owner; !before.empty()) {
            sim::TerritorialEvent header;
            header.kind = "developer";
            header.category = "administrative";
            header.state = before;
            header.cause = "strumento sviluppatore: provincia senza Stato";
            header.source = "developer";
            sim::TerritoryScope scope(gs, header);
            sim::record_province_change(gs, province_id, {gs.today, "owner", 0, 0, before, {}});
        }
    }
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

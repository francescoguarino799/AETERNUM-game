// Map modes (docs/cartography.md): the selector on the right edge of the map,
// the thematic colours with their legend, the lines of the map tooltip and the
// small chart of the panel. What a mode shows comes from game::thematic_map;
// this file lays it out and routes clicks. Showing a mode never changes the game.
#include <algorithm>
#include <cmath>

#include "app/application.hpp"
#include "app/style.hpp"
#include "sim/date.hpp"

namespace aeternum::app {

using namespace style;

namespace {

bool inside(const game::ScreenBox& b, float x, float y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }

render::Rgba to_rgba(const game::Rgba& c) { return render::Rgba{c[0], c[1], c[2], c[3]}; }

constexpr render::Rgba kLegendPanel{20, 17, 13, 228};
constexpr std::size_t kReligionRows = 12;  // more religions are summed in one line: the legend stays short

std::optional<game::Theme> theme_of(render::MapMode m) {
    switch (m) {
        case render::MapMode::Economy: return game::Theme::Economy;
        case render::MapMode::Religion: return game::Theme::Religion;
        case render::MapMode::Evolution: return game::Theme::Evolution;
        default: return std::nullopt;
    }
}

}  // namespace

void Application::refresh_thematic() {
    thematic_.reset();
    const auto theme = theme_of(mode_);
    if (!theme || !world_) return;
    if (!theme_rules_) {
        notify("Mappe tematiche non disponibili: data/rules/map_modes.json non è stato letto");
        mode_ = render::MapMode::Political;
        return;
    }
    const sim::GameState* st = sim_ ? &sim_->state() : nullptr;
    const game::ThemeContext ctx{*world_, campaign_, st, economy_rules_ ? &*economy_rules_ : nullptr};
    thematic_ = game::thematic_map(*theme, ctx, *theme_rules_);
    thematic_month_ = st ? st->months_run : 0;
    std::vector<render::Rgba> colors;
    colors.reserve(thematic_->colors.size());
    for (const game::Rgba& c : thematic_->colors) colors.push_back(to_rgba(c));
    renderer_->set_province_colors(mode_, colors);  // a few thousand texels: cheap, and only when something changed
    minimap_dirty_ = true;
}

// The selector: five square buttons in a column against the right edge (beside
// the national panel when it is open), so the minimap corner and the left rail
// keep their own controls.
void Application::draw_map_lens() {
    const float s = hud_.scale;
    struct Lens {
        render::MapMode mode;
        HudIcon icon;
        const char* title;
        const char* tip;
    };
    static const Lens lenses[] = {
        {render::MapMode::Political, HudIcon::Flag, "Mappa politica", "Tasto 2. Stati, confini, capitali e occupazioni."},
        {render::MapMode::Economy, HudIcon::Coin, "Mappa economica", "Tasto 7. Sviluppo delle province; entrate del mese nel passaggio del mouse."},
        {render::MapMode::Religion, HudIcon::Temple, "Mappa religiosa", "Tasto 8. Religione della corte dello Stato titolare (lo scenario non ha la religione delle province)."},
        {render::MapMode::Evolution, HudIcon::Chart, "Evoluzione delle regioni", "Tasto 9. Occupazioni, liberazioni e sviluppo guadagnato durante la partita."},
        {render::MapMode::Physical, HudIcon::Mountain, "Mappa fisica", "Tasto 1. Rilievo, colori del suolo e mari dai raster di Natural Earth."},
    };
    const auto w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    const float right = card_drawn_ ? card_box_.x0 : w;
    const std::vector<game::ScreenBox> boxes = game::map_lens_boxes(hud_, right, h, static_cast<int>(std::size(lenses)));
    if (boxes.empty()) return;
    const game::ScreenBox column{boxes.front().x0 - 5 * s, boxes.front().y0 - 5 * s, boxes.back().x1 + 5 * s, boxes.back().y1 + 5 * s};
    lens_box_ = column;
    hud_blockers_.push_back(column);
    renderer_->overlay_rect(column.x0 - 1.2f * s, column.y0 - 1.2f * s, column.x1 - column.x0 + 2.4f * s, column.y1 - column.y0 + 2.4f * s, kGoldDim);
    renderer_->overlay_rect(column.x0, column.y0, column.x1 - column.x0, column.y1 - column.y0, kGround);
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        const game::ScreenBox& b = boxes[i];
        const Lens& l = lenses[i];
        const bool active = mode_ == l.mode;
        const bool hover = inside(b, mouse_x_, mouse_y_);
        renderer_->overlay_rect(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0, active ? kWine : (hover ? kBronze : kGroundSoft));
        // The active mode: a gold bar on the side facing the map.
        if (active) renderer_->overlay_rect(b.x0 - 4 * s, b.y0 + 4 * s, 2.4f * s, b.y1 - b.y0 - 8 * s, kGoldBright);
        draw_hud_icon(l.icon, (b.x0 + b.x1) * 0.5f, (b.y0 + b.y1) * 0.5f, 20 * s, active ? kGoldBright : (hover ? kGoldBright : kGold));
        const render::MapMode target = l.mode;
        hud_hit(b, [this, target] {
            apply_mode(target);
            update_state_highlight();
        }, l.title, l.tip);
    }
}

void Application::draw_thematic_legend() {
    legend_box_ = {0, 0, 0, 0};
    if (!thematic_) return;
    const float ps = pixel_scale_;
    const float size = 13.0f * ps, row_h = 17.0f * ps, pad = 8.0f * ps, box_w = 18.0f * ps;
    const float max_w = 360.0f * ps;
    // Rows: title, the entries (religions beyond the first rows summed in one), the notes wrapped.
    std::vector<game::LegendEntry> entries = thematic_->legend;
    if (thematic_->theme == game::Theme::Religion) {
        std::vector<game::LegendEntry> named, rest;
        for (const game::LegendEntry& e : entries) (e.label.rfind("nessun dato", 0) == 0 ? rest : named).push_back(e);
        if (named.size() > kReligionRows) {
            std::size_t others = 0;
            for (std::size_t k = kReligionRows; k < named.size(); ++k) others += named[k].provinces;
            const std::size_t n = named.size() - kReligionRows;
            named.resize(kReligionRows);
            named.push_back({game::Rgba{0, 0, 0, 0}, "altre " + std::to_string(n) + " religioni", others});
        }
        named.insert(named.end(), rest.begin(), rest.end());
        entries = std::move(named);
    }
    std::vector<std::string> notes;
    for (const std::string& note : thematic_->notes) {
        std::string line;
        for (std::size_t pos = 0; pos <= note.size();) {
            std::size_t next = note.find(' ', pos);
            if (next == std::string::npos) next = note.size();
            const std::string word = note.substr(pos, next - pos);
            const std::string candidate = line.empty() ? word : line + " " + word;
            if (!line.empty() && ui_width(candidate, size * 0.92f) > max_w) {
                notes.push_back(line);
                line = word;
            } else {
                line = candidate;
            }
            pos = next + 1;
        }
        if (!line.empty()) notes.push_back(line);
    }
    float width = ui_width(thematic_->title, size);
    std::vector<std::string> labels;
    for (const game::LegendEntry& e : entries) {
        labels.push_back(e.label + "  ·  " + std::to_string(e.provinces));
        width = std::max(width, ui_width(labels.back(), size) + box_w + pad);
    }
    for (const std::string& n : notes) width = std::max(width, ui_width(n, size * 0.92f));
    const float rows = 1.0f + static_cast<float>(entries.size()) + 0.4f + static_cast<float>(notes.size());
    float x = hud_.minimap_frame.x0 + pad;
    float y = hud_.minimap_frame.y0 - 14.0f * ps - pad - row_h * rows;
    y = std::max(y, hud_.top_bar.y1 + 10.0f * ps);
    // A tall legend on a short window would cover the left rail: it moves beside it.
    if (!hud_.rail.empty() && game::overlaps({x - pad, y - pad, x + width + pad, y + row_h * rows + pad}, hud_.rail_box)) x = hud_.rail_box.x1 + 2 * pad;
    renderer_->overlay_rect(x - pad, y - pad, width + 2 * pad, row_h * rows + 2 * pad, kLegendPanel);
    renderer_->overlay_rect(x - pad, y - pad, width + 2 * pad, 1.2f * ps, kGoldDim);
    ui_text(thematic_->title, x, y + size * 0.9f, size, kText);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const float row = y + row_h * static_cast<float>(i + 1);
        if (entries[i].color[3] > 0) renderer_->overlay_rect(x, row + 3.0f * ps, box_w, row_h - 7.0f * ps, to_rgba(entries[i].color));
        ui_text(labels[i], x + box_w + pad, row + size * 0.9f, size, kTextDim);
    }
    for (std::size_t i = 0; i < notes.size(); ++i) {
        const float row = y + row_h * (1.4f + static_cast<float>(entries.size() + i));
        ui_text(notes[i], x, row + size * 0.85f, size * 0.92f, render::Rgba{150, 138, 110, 255});
    }
    legend_box_ = {x - pad, y - pad, x + width + pad, y + row_h * rows + pad};
    hud_blockers_.push_back(legend_box_);
}

std::vector<std::string> Application::thematic_tooltip(std::uint32_t province) const {
    std::vector<std::string> lines;
    const auto theme = theme_of(mode_);
    if (!theme || !world_ || province >= world_->provinces.size()) return lines;
    const game::ThemeContext ctx{*world_, campaign_, sim_ ? &sim_->state() : nullptr, economy_rules_ ? &*economy_rules_ : nullptr};
    lines.push_back(world_->provinces[province].name);
    for (const game::CardRow& r : game::theme_rows(*theme, ctx, province)) lines.push_back(r.label + ": " + r.value);
    return lines;
}

// Steps of a value over the days of the game, with the first and last value and the dates.
void Application::draw_card_chart(const game::CardChart& chart, float x, float y, float w, float h) {
    if (chart.points.size() < 2) return;
    const float ps = pixel_scale_;
    const int d0 = chart.points.front().first, d1 = std::max(chart.points.back().first, d0 + 1);
    int lo = chart.points.front().second, hi = lo;
    for (const auto& [day, v] : chart.points) {
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    lo = std::max(0, lo - 1);
    hi = std::max(hi + 1, lo + 2);
    const float left = x + 30 * ps, right = x + w - 6 * ps, top = y + 6 * ps, bottom = y + h - 18 * ps;
    renderer_->overlay_rect(x, y, w, h, render::Rgba{26, 21, 15, 235});
    renderer_->overlay_rect(left, bottom, right - left, 1.0f * ps, kGoldDim);
    renderer_->overlay_rect(left, top, 1.0f * ps, bottom - top, kGoldDim);
    auto px = [&](int day) { return left + (right - left) * static_cast<float>(day - d0) / static_cast<float>(d1 - d0); };
    auto py = [&](int v) { return bottom - (bottom - top) * static_cast<float>(v - lo) / static_cast<float>(hi - lo); };
    const float small = 11.0f * ps;
    ui_text(std::to_string(hi), x + 4 * ps, top + small * 0.8f, small, kTextDim);
    ui_text(std::to_string(lo), x + 4 * ps, bottom, small, kTextDim);
    for (std::size_t k = 1; k < chart.points.size(); ++k) {
        const auto& [a_day, a_v] = chart.points[k - 1];
        const auto& [b_day, b_v] = chart.points[k];
        renderer_->overlay_line(px(a_day), py(a_v), px(b_day), py(b_v), 2.0f * ps, kGoldBright);
    }
    // The biggest rise is marked: where the province changed most.
    std::size_t best = 0;
    int jump = 0;
    for (std::size_t k = 1; k < chart.points.size(); ++k)
        if (chart.points[k].first == chart.points[k - 1].first && chart.points[k].second - chart.points[k - 1].second > jump) {
            jump = chart.points[k].second - chart.points[k - 1].second;
            best = k;
        }
    if (best > 0) {
        const float cx = px(chart.points[best].first), cy = py(chart.points[best].second);
        renderer_->overlay_rect(cx - 2.5f * ps, cy - 2.5f * ps, 5 * ps, 5 * ps, kGold);
    }
    const std::string first = sim::format_it(sim::from_serial(d0)), last = sim::format_it(sim::from_serial(chart.points.back().first));
    ui_text(first, left, y + h - 4 * ps, small, kTextDim);
    ui_text(last, right - ui_width(last, small), y + h - 4 * ps, small, kTextDim);
    const std::string unit = chart.unit;
    ui_text(unit, left + 6 * ps, top + small * 0.9f, small, kTextDim);
}

}  // namespace aeternum::app

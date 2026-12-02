// Map modes (docs/cartography.md): the selector on the right edge of the map,
// the thematic colours with their legend, the lines of the map tooltip and the
// small chart of the panel. What a mode shows comes from game::thematic_map;
// this file lays it out and routes clicks. Showing a mode never changes the game.
#include <algorithm>
#include <cmath>

#include "app/application.hpp"
#include "app/style.hpp"
#include "game/hud_chrome.hpp"
#include "ui/components.hpp"
#include "game/market_map.hpp"
#include "sim/date.hpp"

namespace aeternum::app {

using namespace style;

namespace {


render::Rgba to_rgba(const game::Rgba& c) { return render::Rgba{c[0], c[1], c[2], c[3]}; }

constexpr std::size_t kReligionRows = 12;
constexpr float kLensBar = 3;  // the gold bar of the active map mode, on the side facing the map  // more religions are summed in one line: the legend stays short

std::optional<game::Theme> theme_of(render::MapMode m) {
    switch (m) {
        case render::MapMode::Economy: return game::Theme::Economy;
        case render::MapMode::Religion: return game::Theme::Religion;
        case render::MapMode::Evolution: return game::Theme::Evolution;
        default: return std::nullopt;
    }
}

// The trade network on the economic map (phase 2.4): one look for the map and its legend.
constexpr render::Rgba kLinkUsed{66, 44, 24, 215};
constexpr render::Rgba kLinkIdle{66, 44, 24, 95};
constexpr render::Rgba kLinkClosed{160, 48, 36, 210};
constexpr render::Rgba kMarketRim{236, 222, 182, 235};
constexpr render::Rgba kMarketCore{70, 50, 28, 255};
float link_width(const game::MarketLink& l, sim::Quantity max_used, float ps) {
    if (!l.open) return 1.4f * ps;
    const float w = game::link_weight(l.used, max_used);
    return w > 0 ? (1.2f + 3.2f * w) * ps : 0.9f * ps;
}
render::Rgba link_color(const game::MarketLink& l) { return !l.open ? kLinkClosed : (l.used > 0 ? kLinkUsed : kLinkIdle); }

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

// The selector of the map modes (phase 2.9: on the components of src/ui). A column against the right edge (beside the
// national panel, or the province panel there, when open), so the minimap corner and the left column keep their own
// controls. Each button runs the same command as its key (run_command: map.mode.*), so mouse, keyboard and keys give
// the same mode, legend and renderer state. Up and Down move between the modes when one has the focus.
void Application::draw_map_lens() {
    lens_box_ = {0, 0, 0, 0};
    if (!ui_) return;
    struct Lens {
        render::MapMode mode;
        const char* command;  // the command of its key (app/commands.cpp)
        const char* icon;     // a semantic icon (ui/icons.cpp)
        const char* label;
        const char* tip;
    };
    static const Lens lenses[] = {
        {render::MapMode::Political, "map.mode.political", "map.political", "Politica", "Stati, confini, capitali e occupazioni."},
        {render::MapMode::Economy, "map.mode.economy", "map.economy", "Economia",
         "Sviluppo delle province, mercati regionali e collegamenti commerciali; entrate del mese nel passaggio del mouse."},
        {render::MapMode::Religion, "map.mode.religion", "map.religion", "Religione",
         "Religione della corte dello Stato titolare (lo scenario non ha la religione delle province)."},
        {render::MapMode::Evolution, "map.mode.evolution", "map.evolution", "Evoluzione", "Occupazioni, liberazioni e sviluppo guadagnato durante la partita."},
        {render::MapMode::Physical, "map.mode.physical", "map.physical", "Fisica", "Rilievo, colori del suolo e mari dai raster di Natural Earth."},
    };
    constexpr int n = static_cast<int>(std::size(lenses));
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const float s = c.scale();
    float right = c.viewport().w;
    if (card_drawn_) right = std::min(right, card_box_.x0 / s);
    if (province_on_right_ && province_box_.x1 > province_box_.x0) right = std::min(right, province_box_.x0 / s);  // phase 2.6
    const game::LensLayout lay = game::map_lens_layout(chrome_, right, n);
    if (lay.buttons.empty()) return;
    const ui::Rect frame{lay.frame.x0, lay.frame.y0, lay.frame.x1 - lay.frame.x0, lay.frame.y1 - lay.frame.y0};
    lens_box_ = {lay.frame.x0 * s, lay.frame.y0 * s, lay.frame.x1 * s, lay.frame.y1 * s};
    const ui::Layer was = c.layer();
    c.set_layer(ui::Layer::Hud);
    c.block("lens", frame);  // no click through the column to the map
    c.fill(frame, t.color("surface.primary", 0.94f), t.size("radius.panel"));
    c.frame(frame, t.size("border.hairline"), t.color("line.subtle"), t.size("radius.panel"));
    std::string run;
    int move_to = -1;
    for (int i = 0; i < n; ++i) {
        const Lens& l = lenses[i];
        const game::ScreenBox& b = lay.buttons[static_cast<std::size_t>(i)];
        const ui::Rect r{b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0};
        const std::string id = std::string("lens.") + l.command;
        const bool active = mode_ == l.mode;
        const ui::Interaction in = c.interact(id, r);
        const float radius = t.size("radius.control");
        // The active mode: a filled button and a gold bar on the side facing the map; the name in gold and bold.
        if (active) c.fill(r, t.color("surface.raised"), radius);
        else if (in.pressed) c.fill(r, t.color("surface.sunken"), radius);
        else if (in.hovered) c.fill(r, t.color("surface.raised", 0.6f), radius);
        if (active) c.fill(ui::Rect{r.x - kLensBar, r.y + 6, kLensBar, r.h - 12}, t.color("text.gold"), 1);
        const float icon = t.size("icon.md");
        const ui::Rgba tone = t.color(active ? "text.gold" : (in.hovered ? "text.primary" : "accent.gold"));
        if (lay.labels) {
            const float xs = t.size("font.xs"), lh = c.line_height(ui::Face::UiBold, xs);
            const float top = r.y + (r.h - icon - lh - 3) * 0.5f;
            c.icon(l.icon, ui::Rect{r.x + (r.w - icon) * 0.5f, top, icon, icon}, tone);
            const ui::Face face = active ? ui::Face::UiBold : ui::Face::Ui;
            const std::string name = c.ellipsize(face, xs, l.label, r.w - 4);
            c.text(face, xs, name, r.x + (r.w - c.text_width(face, xs, name)) * 0.5f, c.centred_baseline(face, xs, top + icon + 3, lh),
                   t.color(active ? "text.gold" : "text.secondary"));
        } else {
            c.icon(l.icon, ui::Rect{r.x + (r.w - icon) * 0.5f, r.y + (r.h - icon) * 0.5f, icon, icon}, tone);
        }
        ui::focus_ring(c, id, r);
        ui::TooltipContent tip;
        tip.title = std::string("Mappa: ") + l.label + (active ? " (attiva)" : "");
        tip.text = l.tip;
        tip.shortcut = l.command;
        c.tooltip(id, std::move(tip));
        if (in.triggered() && !active) run = l.command;
        // Up and Down: the next mode up or down, chosen at once (as the keys 1, 2, 7, 8, 9 do).
        if (in.focused && c.focus().visible()) {
            if (c.key(ui::Key::Up) && i > 0) move_to = i - 1;
            if (c.key(ui::Key::Down) && i + 1 < n) move_to = i + 1;
        }
    }
    if (move_to >= 0) {
        run = lenses[move_to].command;
        c.focus().set(std::string("lens.") + run, true);
    }
    c.set_layer(was);
    if (!run.empty()) run_command(run);  // the same path as the keys (apply_mode: colours, legend, highlight)
}

void Application::draw_thematic_legend() {
    legend_box_ = {0, 0, 0, 0};
    if (!thematic_) return;
    // Rows: the entries (religions beyond the first rows summed in one), the trade network's symbols, the notes.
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
    std::vector<LegendItem> items;
    for (const game::LegendEntry& e : entries) {
        LegendItem item{e.label + "  ·  " + std::to_string(e.provinces), {}};
        if (e.color[3] > 0) {
            const render::Rgba colour = to_rgba(e.color);
            item.swatch = [colour](ui::Context& c, const ui::Rect& r) { c.fill(r, colour); };
        }
        items.push_back(std::move(item));
    }
    // The trade network of the economic map (phase 2.4): its symbols, with the counts of this month, as the map draws them.
    if (thematic_->theme == game::Theme::Economy && sim_) {
        const game::MarketMap mm = game::market_map(sim_->state());
        if (!mm.empty()) {
            items.push_back({"mercato regionale  ·  " + std::to_string(mm.markets.size()), [](ui::Context& c, const ui::Rect& r) {
                                 const float rr = 3.4f, rim = 1.4f, cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f;
                                 c.fill(r, c.theme().color("surface.document"));  // on the land, as on the map
                                 c.fill(ui::Rect{cx - rr - rim, cy - rr - rim, 2 * (rr + rim), 2 * (rr + rim)}, kMarketRim, rr + rim);
                                 c.fill(ui::Rect{cx - rr, cy - rr, 2 * rr, 2 * rr}, kMarketCore, rr);
                             }});
            const auto link = [](bool open, bool used) {
                game::MarketLink sample;  // the busiest link's look for "used" (also before anything was carried)
                sample.open = open;
                sample.used = used ? 1 : 0;
                return [sample](ui::Context& c, const ui::Rect& r) {
                    c.fill(r, c.theme().color("surface.document"));  // on the land, as on the map
                    c.line(r.x, r.y + r.h * 0.5f, r.x + r.w, r.y + r.h * 0.5f, link_width(sample, 1, 1.0f), link_color(sample));
                };
            };
            items.push_back({"collegamento usato l'ultimo mese (spessore: quantità)  ·  " + std::to_string(mm.used), link(true, true)});
            items.push_back({"collegamento aperto, non usato  ·  " + std::to_string(mm.open - std::min(mm.open, mm.used)), link(true, false)});
            if (mm.closed > 0) items.push_back({"collegamento chiuso (guerra o blocco)  ·  " + std::to_string(mm.closed), link(false, false)});
        }
    }
    draw_legend_surface("legend.thematic", thematic_->title, {}, items, thematic_->notes, [this] { show_mode_legend_ = false; });
}

void Application::draw_markets() {
    if (!sim_ || mode_ != render::MapMode::Economy || editing()) return;
    const game::MarketMap mm = game::market_map(sim_->state());
    if (mm.empty()) return;
    const float ps = pixel_scale_;
    const float w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    const float world_px = static_cast<float>(camera_->world_width() * camera_->pixels_per_unit());
    // The copy of a point nearest to `ref_x` (east-west wrap): a link across the date line is drawn the short way.
    const auto near = [&](geo::LonLat at, float ref_x) {
        geo::Vec2 p = to_screen(at);
        if (world_px > 0) {
            while (static_cast<float>(p.x) - ref_x > world_px * 0.5f) p.x -= world_px;
            while (ref_x - static_cast<float>(p.x) > world_px * 0.5f) p.x += world_px;
        }
        return p;
    };
    const float margin = 40.0f * ps;
    const auto visible = [&](float x0, float y0, float x1, float y1) {
        return std::max(x0, x1) > -margin && std::min(x0, x1) < w + margin && std::max(y0, y1) > -margin && std::min(y0, y1) < h + margin;
    };
    for (const game::MarketLink& l : mm.links) {
        const geo::Vec2 a = near(l.a, w * 0.5f), b = near(l.b, static_cast<float>(a.x));
        if (!visible(static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(b.x), static_cast<float>(b.y))) continue;
        renderer_->overlay_line(static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(b.x), static_cast<float>(b.y), link_width(l, mm.max_used, ps),
                                link_color(l));
    }
    const float r = 3.4f * ps, rim = 1.4f * ps;
    for (const game::MarketMarker& m : mm.markets) {
        const geo::Vec2 p = near(m.at, w * 0.5f);
        const auto x = static_cast<float>(p.x), y = static_cast<float>(p.y);
        if (!visible(x, y, x, y)) continue;
        renderer_->overlay_rounded_rect(x - r - rim, y - r - rim, 2 * (r + rim), 2 * (r + rim), r + rim, kMarketRim);
        renderer_->overlay_rounded_rect(x - r, y - r, 2 * r, 2 * r, r, kMarketCore);
    }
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


}  // namespace aeternum::app

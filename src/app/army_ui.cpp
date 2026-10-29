// Armies on the map (docs/military.md): markers, battles and occupations,
// selection, the route of an order (shown first, then confirmed), the panel of
// the selected army with its composition, commander and buttons. The interface
// reads the simulation and changes it only through sim/military.hpp.

#include <algorithm>
#include <cmath>
#include <map>

#include "app/application.hpp"

#include <iostream>

#include "game/army_sprites.hpp"

namespace aeternum::app {

namespace {

constexpr render::Rgba kGold{196, 160, 88, 255};
constexpr render::Rgba kInkDark{24, 20, 16, 235};
constexpr render::Rgba kPanel{18, 14, 10, 232};
constexpr render::Rgba kText{236, 224, 196, 255};
constexpr render::Rgba kSoft{170, 158, 128, 255};
constexpr render::Rgba kWarn{224, 132, 104, 255};
constexpr render::Rgba kRoute{232, 196, 112, 255};
constexpr render::Rgba kPreview{150, 190, 230, 255};
constexpr render::Rgba kBattle{200, 40, 32, 255};
constexpr render::Rgba kButton{120, 30, 26, 235};
constexpr render::Rgba kButtonOff{70, 62, 50, 235};

bool inside(const game::ScreenBox& b, float x, float y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }

render::Rgba nation_color(const world::Campaign* c, const std::string& tag) {
    const world::Nation* n = c ? c->nation(tag) : nullptr;
    return n ? render::Rgba{n->color[0], n->color[1], n->color[2], 255} : render::Rgba{120, 120, 120, 255};
}

}  // namespace

std::string Application::province_name(const std::string& id) const {
    const int v = movement_graph_ ? movement_graph_->index(id) : -1;
    if (world_ && v >= 0 && static_cast<std::size_t>(v) < world_->provinces.size()) return world_->provinces[static_cast<std::size_t>(v)].name;
    return id;
}

void Application::clear_route_preview() {
    route_preview_to_.clear();
    route_preview_ = sim::PathResult{};
}

void Application::draw_armies() {
    army_boxes_.clear();
    if (!sim_ || !campaign_ || !movement_graph_ || !world_) return;
    const sim::GameState& st = sim_->state();
    const float ps = pixel_scale_;
    const float w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    const double world_px = camera_->world_width() * camera_->pixels_per_unit();
    // Screen position of a province's label point, the copy nearest to `near_x`.
    auto screen = [&](const std::string& province, float near_x) -> std::optional<geo::Vec2> {
        const int v = movement_graph_->index(province);
        if (v < 0) return std::nullopt;
        geo::Vec2 p = to_screen(movement_graph_->point(v));
        if (world_px > 0) {
            while (p.x - near_x > world_px / 2) p.x -= world_px;
            while (near_x - p.x > world_px / 2) p.x += world_px;
        }
        return p;
    };
    auto on_screen = [&](float x, float y) { return x > -20 && x < w + 20 && y > 46.0f * ps && y < h + 20; };

    // Occupied provinces are hatched by the map renderer (occupation_colors). An
    // occupation under way is not one yet: a thin bar of the days gone, in the
    // occupier's colour, under the province's centre.
    for (const auto& [id, o] : st.occupations) {
        const auto at = screen(id, w * 0.5f);
        if (!at || !on_screen(static_cast<float>(at->x), static_cast<float>(at->y))) continue;
        const float days = static_cast<float>(military_rules_ ? military_rules_->occupation_days : 30);
        const float share = std::clamp(static_cast<float>(o.days) / std::max(1.0f, days), 0.0f, 1.0f);
        const float bw = 26.0f * ps, bh = 4.0f * ps, x = static_cast<float>(at->x) - bw * 0.5f, y = static_cast<float>(at->y) + 10.0f * ps;
        renderer_->overlay_rect(x - ps, y - ps, bw + 2 * ps, bh + 2 * ps, kInkDark);
        renderer_->overlay_rect(x, y, bw, bh, render::Rgba{60, 50, 38, 230});
        renderer_->overlay_rect(x, y, bw * share, bh, nation_color(campaign_, o.tag));
    }
    // Battles: two crossed strokes in red.
    for (const auto& [id, b] : st.battles) {
        const auto at = screen(b.province, w * 0.5f);
        if (!at || !on_screen(static_cast<float>(at->x), static_cast<float>(at->y))) continue;
        const float x = static_cast<float>(at->x), y = static_cast<float>(at->y) - 34.0f * ps, r = 8.0f * ps;
        renderer_->overlay_line(x - r, y - r, x + r, y + r, 3.0f * ps, kBattle);
        renderer_->overlay_line(x - r, y + r, x + r, y - r, 3.0f * ps, kBattle);
    }

    // The route of the selected army: the order being followed, and a route shown before confirming.
    auto draw_route = [&](const std::string& from, const std::vector<std::string>& provinces, render::Rgba color, float width) {
        auto at = screen(from, w * 0.5f);
        if (!at) return;
        for (const std::string& p : provinces) {
            const auto next = screen(p, static_cast<float>(at->x));
            if (!next) break;
            renderer_->overlay_line(static_cast<float>(at->x), static_cast<float>(at->y), static_cast<float>(next->x), static_cast<float>(next->y), width, color);
            renderer_->overlay_rect(static_cast<float>(next->x) - 2.5f * ps, static_cast<float>(next->y) - 2.5f * ps, 5.0f * ps, 5.0f * ps, color);
            at = next;
        }
        if (!provinces.empty()) {  // destination: a diamond
            const float x = static_cast<float>(at->x), y = static_cast<float>(at->y), r = 7.0f * ps;
            renderer_->overlay_triangle(x - r, y, x, y - r, x + r, y, color);
            renderer_->overlay_triangle(x - r, y, x, y + r, x + r, y, color);
            renderer_->overlay_rect(x - 3.0f * ps, y - 3.0f * ps, 6.0f * ps, 6.0f * ps, kInkDark);
        }
    };
    if (const auto it = st.armies.find(selected_army_); it != st.armies.end()) {
        const sim::Army& a = it->second;
        if (a.moving()) {
            std::vector<std::string> path = a.order.path;
            if (path.empty() && military_rules_) {  // just loaded: the route is rebuilt on the next day; show it now
                const sim::PathResult r = sim::plan_route(st, *military_rules_, *movement_graph_, a.id, a.order.destination);
                if (r.found) path.assign(r.provinces.begin() + 1, r.provinces.end());
            }
            draw_route(a.province, path, a.retreating ? kWarn : kRoute, 3.0f * ps);
        }
        if (route_preview_.found && route_preview_.provinces.size() > 1)
            draw_route(route_preview_.provinces.front(), std::vector<std::string>(route_preview_.provinces.begin() + 1, route_preview_.provinces.end()), kPreview,
                       2.0f * ps);
    }

    // Armies as 3D miniatures (miniature_ui.cpp); the 2D figures below only when
    // the models could not be loaded, or asked for (script "armies 2d").
    load_miniatures();
    if (minis_ready_ && armies_3d_) {
        draw_armies_3d();
        return;
    }
    // 2D: miniatures when the map is close enough (a figure per kind of
    // regiment the army has, the nation's banner, its strength), a compact
    // marker when continents are in view. Armies of one province stand side by
    // side, centred on the province's point; nothing is placed where the
    // simulation does not put it.
    load_army_sprites();
    const game::ArmyDetail detail = game::army_detail(camera_->pixels_per_unit() / ps);
    const bool miniatures = detail.miniature && army_sprites_ready_;
    std::map<std::string, std::vector<std::uint64_t>> by_province;
    for (const auto& [id, a] : st.armies) by_province[a.province].push_back(id);
    const float fig = static_cast<float>(game::kSpriteSize * detail.scale) * ps;  // one figure, whole pixels of the sheet
    auto group_width = [&](const game::ArmyFigures& f) {
        if (!miniatures) return 24.0f * ps;
        const float n = static_cast<float>(std::max<std::size_t>(1, f.units.size()));
        return 10.0f * ps + fig + (n - 1.0f) * fig * 0.62f;
    };
    army_hover_ = 0;
    // Images and text are drawn in batches by texture: all the figures first (one
    // atlas, one draw call), then the banners grouped by state, then the labels,
    // instead of a draw call per army for each of them.
    struct FigureDraw {
        const game::ArmyAtlas::Figure* figure;
        float x, y, alpha;
        render::Rgba colour;
    };
    struct BannerDraw {
        const game::CardSymbol* symbol;
        float x, y, w, h;
    };
    struct LabelDraw {
        std::string text;
        float x, y, size;
        render::Rgba colour;
    };
    std::vector<FigureDraw> figure_draws;
    std::vector<BannerDraw> banner_draws;
    std::vector<LabelDraw> label_draws;
    for (const auto& [province, ids] : by_province) {
        const auto p = screen(province, w * 0.5f);
        if (!p) continue;
        std::vector<game::ArmyFigures> figures;
        float total = 0;
        for (const std::uint64_t id : ids) {
            figures.push_back(game::army_figures(st.armies.at(id)));
            total += group_width(figures.back()) + 4.0f * ps;
        }
        float x = static_cast<float>(p->x) - total * 0.5f;
        for (std::size_t k = 0; k < ids.size(); ++k) {
            const std::uint64_t id = ids[k];
            const sim::Army& a = st.armies.at(id);
            const game::ArmyFigures& f = figures[k];
            const float gw = group_width(f);
            const render::Rgba colour = nation_color(campaign_, a.owner);
            const bool selected = id == selected_army_;
            const render::Rgba edge = selected ? kGold : (a.battle != 0 ? kBattle : kInkDark);
            if (!miniatures) {
                // Compact marker: the owner's colour and the number of regiments.
                const float mw = 24.0f * ps, mh = 17.0f * ps, y = static_cast<float>(p->y) - mh - 9.0f * ps;
                if (!(x + mw < 0 || x > w || y + mh < 46.0f * ps || y > h)) {
                    const float b = (selected ? 2.5f : 1.5f) * ps;
                    renderer_->overlay_rect(x - b, y - b, mw + 2 * b, mh + 2 * b, edge);
                    renderer_->overlay_rect(x, y, mw, mh, colour);
                    const std::string count = std::to_string(a.regiments.size());
                    const int luminance = (colour.r * 299 + colour.g * 587 + colour.b * 114) / 1000;
                    ui_text(count, x + (mw - ui_width(count, 12.0f * ps)) * 0.5f, y + mh - 4.5f * ps, 12.0f * ps, luminance > 140 ? kInkDark : kText);
                    if (a.moving())
                        renderer_->overlay_triangle(x + mw - 1.0f * ps, y + mh * 0.5f - 4.0f * ps, x + mw - 1.0f * ps, y + mh * 0.5f + 4.0f * ps,
                                                    x + mw + 6.0f * ps, y + mh * 0.5f, a.retreating ? kWarn : kGold);
                    renderer_->overlay_rect(x + mw * 0.5f - 0.75f * ps, y + mh, 1.5f * ps, 9.0f * ps, kInkDark);
                    army_boxes_.push_back({{x - b, y - b, x + mw + b, y + mh + b}, id});
                }
                x += gw + 4.0f * ps;
                continue;
            }
            // Miniature: feet on the province's point, banner on the left, strength below.
            const float plate_h = 15.0f * ps;
            const float feet = static_cast<float>(p->y) + 2.0f * ps;
            const float top = feet - fig - 12.0f * ps;
            const game::ScreenBox box{x - 2.0f * ps, top - 2.0f * ps, x + gw + 2.0f * ps, feet + plate_h + 2.0f * ps};
            x += gw + 4.0f * ps;
            if (box.x1 < 0 || box.x0 > w || box.y1 < 46.0f * ps || box.y0 > h) continue;
            if (selected || a.battle != 0) {
                const float t = 1.5f * ps;
                renderer_->overlay_rect(box.x0, box.y0, box.x1 - box.x0, t, edge);
                renderer_->overlay_rect(box.x0, box.y1 - t, box.x1 - box.x0, t, edge);
                renderer_->overlay_rect(box.x0, box.y0, t, box.y1 - box.y0, edge);
                renderer_->overlay_rect(box.x1 - t, box.y0, t, box.y1 - box.y0, edge);
            }
            // Ground shadow; the figures, banners and labels are queued and drawn
            // after the loop, layer by layer (see below).
            renderer_->overlay_rect(box.x0 + 8.0f * ps, feet - 3.0f * ps, gw - 10.0f * ps, 4.0f * ps, render::Rgba{20, 16, 12, 110});
            const float fx0 = box.x0 + 2.0f * ps + 10.0f * ps;
            for (std::size_t i = f.units.size(); i-- > 0;) {  // back to front: the most numerous kind in front
                const game::ArmyAtlas::Figure* fg = army_atlas_.find(f.units[i]);
                if (!fg) continue;
                figure_draws.push_back({fg, fx0 + static_cast<float>(i) * fig * 0.62f, feet - fig, a.retreating ? 0.65f : 1.0f, colour});
            }
            // Banner: a staff with the state's symbol, or its colour when none is documented.
            const float staff_x = box.x0 + 5.0f * ps;
            renderer_->overlay_rect(staff_x, top, 1.5f * ps, feet - top, render::Rgba{70, 52, 34, 255});
            const auto sym = state_symbols_.find(a.owner);
            const float bw = 15.0f * ps, bh = 12.0f * ps;
            if (sym != state_symbols_.end() && sym->second.present) {
                renderer_->overlay_rect(staff_x + 1.5f * ps, top, bw + 2 * ps, bh + 2 * ps, kInkDark);
                banner_draws.push_back({&sym->second, staff_x + 2.5f * ps, top + ps, bw, bh});
            } else {
                renderer_->overlay_rect(staff_x + 1.5f * ps, top, bw, bh, colour);
                renderer_->overlay_rect(staff_x + 1.5f * ps, top + bh, bw, 1.0f * ps, kInkDark);
            }
            // Strength plate: men.
            const std::string strength = game::short_strength(f.men);
            const float size = 12.0f * ps;
            const float sw = ui_width(strength, size) + 10.0f * ps;
            const float px = box.x0 + (box.x1 - box.x0 - sw) * 0.5f;
            renderer_->overlay_rect(px, feet + 1.0f * ps, sw, plate_h - 2.0f * ps, kInkDark);
            renderer_->overlay_rect(px, feet + 1.0f * ps, sw, 1.0f * ps, colour);
            label_draws.push_back({strength, px + 5.0f * ps, feet + plate_h - 4.0f * ps, size, a.battle != 0 ? kWarn : kText});
            if (a.moving())
                renderer_->overlay_triangle(box.x1 - 1.0f * ps, top + 4.0f * ps, box.x1 - 1.0f * ps, top + 12.0f * ps, box.x1 + 6.0f * ps, top + 8.0f * ps,
                                            a.retreating ? kWarn : kGold);
            army_boxes_.push_back({box, id});
        }
    }
    for (const FigureDraw& d : figure_draws) {
        renderer_->overlay_image_part(army_atlas_texture_, d.x, d.y, fig, fig, d.figure->base.u0, 0.0f, d.figure->base.u1, 1.0f, d.alpha);
        renderer_->overlay_image_part(army_atlas_texture_, d.x, d.y, fig, fig, d.figure->mask.u0, 0.0f, d.figure->mask.u1, 1.0f, d.alpha,
                                      d.colour);  // the team colour is the nation's
    }
    std::stable_sort(banner_draws.begin(), banner_draws.end(), [](const BannerDraw& a, const BannerDraw& b) { return a.symbol->file < b.symbol->file; });
    for (const BannerDraw& d : banner_draws) draw_symbol_box(*d.symbol, d.x, d.y, d.w, d.h, 1.0f, kInkDark, false);
    for (const LabelDraw& d : label_draws) ui_text(d.text, d.x, d.y, d.size, d.colour);
    for (auto it = army_boxes_.rbegin(); it != army_boxes_.rend(); ++it)
        if (cursor_on_map_ && inside(it->first, mouse_x_, mouse_y_)) {
            army_hover_ = it->second;
            break;
        }
}

// The army or the province under the cursor: what the simulation says of it.
// For a province, only when there is something military to tell (an army, an
// occupation under way, an occupier): owner and controller apart.
void Application::draw_map_tooltip() {
    if (!sim_ || !campaign_ || editing()) return;
    const sim::GameState& st = sim_->state();
    const float ps = pixel_scale_;
    std::vector<std::string> lines;
    if (!ruler_hover_.empty()) {
        // The ruler's name on the map (docs/rulers.md): full name, title, age on the game's
        // date, religion, culture, source; what is not documented is said to be unknown.
        lines = game::ruler_identity(st, ruler_hover_).tooltip();
    } else if (const auto it = st.armies.find(army_hover_); it != st.armies.end()) {
        const sim::Army& a = it->second;
        const world::Nation* n = campaign_->nation(a.owner);
        const game::ArmyFigures f = game::army_figures(a);
        lines.push_back("Esercito " + std::to_string(a.id) + " · " + (n ? n->name : a.owner));
        std::string mix;
        for (std::size_t i = 0; i < f.units.size(); ++i) {
            const sim::UnitType* u = military_rules_ ? military_rules_->unit(f.units[i]) : nullptr;
            mix += (mix.empty() ? "" : ", ") + (u ? u->name : f.units[i]) + " ×" + std::to_string(f.counts[i]);
        }
        lines.push_back(std::to_string(a.regiments.size()) + " reggimenti, " + std::to_string(f.men) + " uomini" + (mix.empty() ? "" : ": " + mix));
        if (const auto c = st.commanders.find(a.commander); c != st.commanders.end()) lines.push_back("Comandante: " + c->second.name);
        else lines.push_back("Comandante: nessuno");
        if (a.battle != 0) lines.push_back("In battaglia");
        else if (a.retreating) lines.push_back("In ritirata verso " + province_name(a.order.destination));
        else if (a.moving()) lines.push_back("In marcia verso " + province_name(a.order.destination));
        lines.push_back("Posizione: " + province_name(a.province));
        if (const auto g = army_group_size_.find(a.id); g != army_group_size_.end() && g->second > 1)
            lines.push_back("Con altri " + std::to_string(g->second - 1) + (g->second == 2 ? " esercito" : " eserciti") + " dello stesso Stato qui vicino: avvicina la vista per separarli");
    } else if (cursor_on_map_ && hover_.province && render::thematic(mode_)) {
        lines = thematic_tooltip(*hover_.province);  // what the thematic map shows of this province
    } else if (cursor_on_map_ && hover_.province && mode_ == render::MapMode::Political) {
        const world::ProvinceRecord& p = world_->provinces[*hover_.province];
        const world::ProvinceState* ps_state = campaign_->state(p.id);
        const auto occ = st.occupations.find(p.id);
        int armies = 0;
        for (const auto& [id, a] : st.armies) armies += a.province == p.id ? 1 : 0;
        const bool occupied = ps_state && !ps_state->controller.empty() && ps_state->controller != ps_state->owner;
        if (!ps_state || (!occupied && occ == st.occupations.end() && armies == 0)) return;
        auto name = [&](const std::string& tag) {
            const world::Nation* n = campaign_->nation(tag);
            return n ? n->name : tag;
        };
        lines.push_back(p.name);
        lines.push_back("Proprietario: " + (ps_state->owner.empty() ? std::string("nessuno") : name(ps_state->owner)));
        if (occupied) lines.push_back("Controllata da: " + name(ps_state->controller) + " (occupata)");
        else lines.push_back("Controllata dal proprietario");
        if (occ != st.occupations.end())
            lines.push_back("Occupazione in corso: " + std::to_string(occ->second.days) + " di " +
                            std::to_string(military_rules_ ? military_rules_->occupation_days : 30) + " giorni (" + name(occ->second.tag) + ")");
        if (armies > 0) lines.push_back(std::to_string(armies) + (armies == 1 ? " esercito presente" : " eserciti presenti"));
        if (military_rules_ && military_rules_->capitals_need_siege && campaign_->nation(ps_state->owner) &&
            campaign_->nation(ps_state->owner)->capital == p.id)
            lines.push_back("Capitale: si occupa solo con un assedio, non ancora simulato");
    }
    if (lines.empty()) return;
    const float size = 14.0f * ps;
    float tw = 0;
    for (const std::string& l : lines) tw = std::max(tw, ui_width(l, size));
    const float th = 12.0f * ps + 20.0f * ps * static_cast<float>(lines.size());
    const float w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    float tx = mouse_x_ + 18.0f * ps, ty = mouse_y_ + 20.0f * ps;
    if (tx + tw + 24.0f * ps > w) tx = mouse_x_ - tw - 36.0f * ps;
    if (ty + th > h) ty = mouse_y_ - th - 10.0f * ps;
    renderer_->overlay_rect(tx, ty, tw + 24.0f * ps, th, kPanel);
    renderer_->overlay_rect(tx, ty, tw + 24.0f * ps, 1.2f * ps, kGold);
    float ly = ty + 20.0f * ps;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        ui_text(lines[i], tx + 12.0f * ps, ly, size, i == 0 ? kRoute : kText);
        ly += 20.0f * ps;
    }
}

// The figures of assets/armies/toen (CC BY 4.0), cut and masked once.
void Application::load_army_sprites() {
    if (army_sprites_tried_) return;
    army_sprites_tried_ = true;
    std::string error;
    const auto sheet = heraldry::decode_image(options_.root / "assets/armies/toen/tileset-v1.0.png", error);
    if (!sheet) {
        std::cerr << "AETERNUM: army miniatures not available (" << error << "): compact markers only\n";
        return;
    }
    army_atlas_ = game::build_army_atlas(*sheet);
    if (army_atlas_.figures.empty()) return;
    army_atlas_texture_ = render::MapRenderer::create_image_texture(army_atlas_.width, army_atlas_.height, army_atlas_.rgba.data(), true);
    army_sprites_ready_ = army_atlas_texture_ != 0;
}

float Application::draw_army_panel(float y) {
    army_buttons_.clear();
    if (!sim_ || !movement_graph_) return y;
    const sim::GameState& st = sim_->state();
    const auto it = st.armies.find(selected_army_);
    if (it == st.armies.end()) return y;
    const sim::Army& a = it->second;
    const float ps = pixel_scale_, size = 15.0f * ps, line = 21.0f * ps, pad = 14.0f * ps;
    const float x = hud_.left_column, wpanel = 500.0f * ps;
    struct Line {
        std::string text;
        render::Rgba color;
    };
    std::vector<Line> lines;
    const bool mine = a.owner == st.player;
    lines.push_back({"Si trova a: " + province_name(a.province), kText});
    // Composition by type: regiments, men over full strength, average morale.
    struct Group {
        int regiments = 0, men = 0, max_men = 0;
        std::int64_t morale = 0, max_morale = 0;
    };
    std::map<std::string, Group> groups;
    for (const sim::Regiment& r : a.regiments) {
        Group& g = groups[r.type];
        ++g.regiments;
        g.men += r.men;
        g.max_men += r.max_men;
        g.morale += r.morale;
        g.max_morale += r.max_morale;
    }
    for (const auto& [type, g] : groups) {
        const sim::UnitType* u = military_rules_ ? military_rules_->unit(type) : nullptr;
        const int morale = g.max_morale > 0 ? static_cast<int>(g.morale * 100 / g.max_morale) : 0;
        lines.push_back({(u ? u->name : type) + " ×" + std::to_string(g.regiments) + ": " + std::to_string(g.men) + "/" + std::to_string(g.max_men) +
                             " uomini, morale " + std::to_string(morale) + "%",
                         morale < 40 ? kWarn : kText});
    }
    if (economy_rules_) {
        sim::Money upkeep = 0;
        for (const sim::Regiment& r : a.regiments)
            if (const auto* u = economy_rules_->unit(r.type)) upkeep += u->upkeep_monthly;
        lines.push_back({"Mantenimento " + sim::format_money(upkeep) + " ducati al mese", kSoft});
    }
    if (const auto c = st.commanders.find(a.commander); c != st.commanders.end())
        lines.push_back({"Comandante: " + c->second.name + ", abilità " + std::to_string(c->second.skill) + ", " + std::to_string(c->second.battles) + " battaglie",
                         kText});
    else
        lines.push_back({"Nessun comandante", kSoft});
    if (a.battle != 0) {
        if (const auto b = st.battles.find(a.battle); b != st.battles.end()) {
            const std::string other = b->second.attacker == a.owner ? b->second.defender : b->second.attacker;
            const world::Nation* n = campaign_ ? campaign_->nation(other) : nullptr;
            lines.push_back({"In battaglia contro " + (n ? n->name : other) + ", giorno " + std::to_string(b->second.days) + "; perdite " +
                                 std::to_string(b->second.attacker == a.owner ? b->second.attacker_losses : b->second.defender_losses),
                             kWarn});
        }
    } else if (a.retreating) {
        lines.push_back({"In ritirata verso " + province_name(a.order.destination), kWarn});
    } else if (a.moving() && military_rules_) {
        lines.push_back({"In marcia verso: " + province_name(a.order.destination), kText});
        const int days = sim::days_to_arrival(st, *military_rules_, *movement_graph_, a);
        if (days >= 0)
            lines.push_back({"Arrivo previsto tra " + std::to_string(days) + (days == 1 ? " giorno" : " giorni") + ", il " +
                                 sim::format_it(sim::from_serial(st.today + days)),
                             kRoute});
    } else {
        lines.push_back({"Fermo, nessun ordine", kSoft});
    }
    if (!route_preview_to_.empty()) {
        if (route_preview_.found)
            lines.push_back({"Percorso proposto verso " + province_name(route_preview_to_) + ": " + std::to_string(route_preview_.provinces.size() - 1) +
                                 " province, " + std::to_string(route_preview_.days) + " giorni; Invio o clic destro di nuovo per confermare",
                             kPreview});
        else
            lines.push_back({"Nessun percorso verso " + province_name(route_preview_to_) + ": " + route_preview_.reason, kWarn});
    }
    if (mine) lines.push_back({"Clic destro su una provincia: percorso · Esc: annulla", kSoft});
    else lines.push_back({"Esercito di un altro Stato: nessun ordine possibile", kSoft});

    // Buttons (the player's armies): what is possible is computed by the same checks as the actions.
    struct Button {
        std::string id, label, why;
    };
    std::vector<Button> buttons;
    if (mine) {
        std::uint64_t partner = 0;
        for (const auto& [oid, o] : st.armies)
            if (oid != a.id && o.owner == a.owner && o.province == a.province && o.battle == 0 && !o.retreating) partner = oid;
        std::uint64_t free = 0;
        for (const auto& [cid, c] : st.commanders)
            if (c.owner == a.owner && c.army == 0) free = cid;
        const std::string busy = a.battle != 0 ? "l'esercito sta combattendo" : a.retreating ? "l'esercito è in ritirata" : "";
        buttons.push_back({"split", "Dividi", !busy.empty() ? busy : a.regiments.size() < 2 ? "serve almeno due reggimenti" : ""});
        buttons.push_back({"merge", "Unisci", !busy.empty() ? busy : partner == 0 ? "nessun altro esercito tuo in questa provincia" : ""});
        if (a.commander != 0) buttons.push_back({"commander", "Togli comandante", busy});
        else buttons.push_back({"commander", "Assegna comandante", free == 0 ? "nessun comandante libero: assumilo dalla scheda Economia" : ""});
        buttons.push_back({"stop", "Ferma", !busy.empty() ? busy : !a.moving() ? "l'esercito non ha ordini" : ""});
        buttons.push_back({"disband", "Sciogli", busy});
    }
    const float bh = 26.0f * ps;
    const float hpanel = pad * 2 + 24.0f * ps + line * static_cast<float>(lines.size()) + (buttons.empty() ? 0.0f : bh + 12.0f * ps);
    draw_ornate_frame({x, y, x + wpanel, y + hpanel}, render::Rgba{20, 16, 11, 246}, hud_.scale);
    float baseline = y + pad + 15.0f * ps;
    const world::Nation* owner = campaign_ ? campaign_->nation(a.owner) : nullptr;
    ui_text("Esercito " + std::to_string(a.id) + (owner ? " · " + owner->name : std::string{}) + " · " + std::to_string(a.men()) + " uomini", x + pad, baseline,
            17.0f * ps, kRoute);
    baseline += 6.0f * ps;
    for (const Line& l : lines) {
        baseline += line;
        std::string text = l.text;
        while (text.size() > 4 && ui_width(text, size) > wpanel - 2 * pad) {
            text.pop_back();
            while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) text.pop_back();
        }
        ui_text(text, x + pad, baseline, size, l.color);
    }
    float bx = x + pad;
    const float by = baseline + 12.0f * ps;
    for (const Button& b : buttons) {
        const float bw = ui_width(b.label, 14.0f * ps) + 20.0f * ps;
        const bool ok = b.why.empty();
        renderer_->overlay_rect(bx, by, bw, bh, ok ? kButton : kButtonOff);
        renderer_->overlay_rect(bx, by + bh - 2.0f * ps, bw, 2.0f * ps, kGold);
        ui_text(b.label, bx + 10.0f * ps, by + bh - 8.0f * ps, 14.0f * ps, ok ? kText : kSoft);
        army_buttons_.push_back({{bx, by, bx + bw, by + bh}, ok ? b.id : "!" + b.why});
        bx += bw + 8.0f * ps;
    }
    return y + hpanel;
}

bool Application::army_panel_click(float window_x, float window_y) {
    const float x = window_x * pixel_scale_, y = window_y * pixel_scale_;
    for (const auto& [box, id] : army_buttons_) {
        if (!inside(box, x, y)) continue;
        if (!id.empty() && id[0] == '!') notify("Non possibile: " + id.substr(1));
        else run_army_action(id);
        return true;
    }
    return false;
}

bool Application::run_army_action(const std::string& action) {
    if (!sim_ || !military_rules_) return false;
    sim::GameState& st = sim_->state();
    const auto it = st.armies.find(selected_army_);
    if (it == st.armies.end() || it->second.owner != st.player) {
        notify("Non possibile: seleziona un tuo esercito");
        return false;
    }
    const sim::Army a = it->second;
    sim::ActionResult r{false, "azione sconosciuta: " + action};
    if (action == "split") {
        r = sim::split_army(st, a.id);
    } else if (action == "merge") {
        r = {false, "nessun altro esercito tuo in questa provincia"};
        for (const auto& [oid, o] : st.armies)
            if (oid != a.id && o.owner == a.owner && o.province == a.province && o.battle == 0 && !o.retreating) {
                r = sim::merge_armies(st, a.id, oid);
                break;
            }
    } else if (action == "commander") {
        if (a.commander != 0) {
            r = sim::remove_commander(st, a.id);
        } else {
            r = {false, "nessun comandante libero"};
            for (const auto& [cid, c] : st.commanders)
                if (c.owner == a.owner && c.army == 0) {
                    r = sim::assign_commander(st, cid, a.id);
                    break;
                }
        }
    } else if (action == "stop") {
        r = sim::cancel_order(st, a.id);
    } else if (action == "disband") {
        r = sim::disband(st, a.id);
        if (r.ok) {
            selected_army_ = 0;
            clear_route_preview();
        }
    }
    notify(r.ok ? "Fatto: " + st.log.back().text : "Non possibile: " + r.reason);
    return r.ok;
}

bool Application::army_click(float window_x, float window_y) {
    const float x = window_x * pixel_scale_, y = window_y * pixel_scale_;
    for (auto it = army_boxes_.rbegin(); it != army_boxes_.rend(); ++it) {  // the marker drawn last is on top
        if (!inside(it->first, x, y)) continue;
        selected_army_ = it->second;
        clear_route_preview();
        return true;
    }
    return false;
}

void Application::army_order_at(geo::LonLat point) {
    if (!sim_ || !movement_graph_ || !military_rules_) return;
    const auto it = sim_->state().armies.find(selected_army_);
    if (it == sim_->state().armies.end()) return;
    if (it->second.owner != sim_->state().player) {
        notify("Non possibile: l'esercito appartiene a un altro Stato");
        return;
    }
    const game::PickResult hit = query_->pick(point);
    if (!hit.province) {
        notify("Non possibile: la destinazione deve essere una provincia di terra (i mari richiedono le flotte)");
        return;
    }
    const std::string to = world_->provinces[*hit.province].id;
    if (to == route_preview_to_ && route_preview_.found) {  // the same destination again: confirm
        confirm_route();
        return;
    }
    route_preview_to_ = to;
    route_preview_ = sim::plan_route(sim_->state(), *military_rules_, *movement_graph_, selected_army_, to);
    if (!route_preview_.found) notify("Nessun percorso verso " + province_name(to) + ": " + route_preview_.reason);
}

bool Application::confirm_route() {
    if (!sim_ || !movement_graph_ || !military_rules_ || route_preview_to_.empty()) return false;
    const sim::ActionResult r = sim::order_move(sim_->state(), *military_rules_, *movement_graph_, selected_army_, route_preview_to_);
    notify(r.ok ? "Ordine dato: " + sim_->state().log.back().text : "Non possibile: " + r.reason);
    clear_route_preview();
    return r.ok;
}

}  // namespace aeternum::app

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
#include "game/map_query.hpp"
#include "sim/rebellion.hpp"

namespace aeternum::app {

namespace {

constexpr render::Rgba kGold{196, 160, 88, 255};
constexpr render::Rgba kInkDark{24, 20, 16, 235};
constexpr render::Rgba kPanel{18, 14, 10, 232};
constexpr render::Rgba kText{236, 224, 196, 255};
constexpr render::Rgba kWarn{224, 132, 104, 255};
constexpr render::Rgba kRoute{232, 196, 112, 255};
constexpr render::Rgba kPreview{150, 190, 230, 255};
constexpr render::Rgba kBattle{200, 40, 32, 255};

bool inside(const game::ScreenBox& b, float x, float y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }

render::Rgba nation_color(const world::Campaign* c, const std::string& tag) {
    const world::Nation* n = c ? c->nation(tag) : nullptr;
    if (!n && sim::is_rebel_side(tag)) return render::Rgba{game::kRebel[0], game::kRebel[1], game::kRebel[2], 255};  // ED-3.2: the colour of revolts on the map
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
    war_anchor_.clear();
    if (!sim_ || !campaign_ || !movement_graph_ || !world_) return;
    track_battles();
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
    // occupier's colour, under the province's centre. Sieges and battles have their
    // own markers (war_ui.cpp).
    for (const auto& [id, o] : st.occupations) {
        if (o.fortified) continue;
        const auto at = screen(id, w * 0.5f);
        if (!at || !on_screen(static_cast<float>(at->x), static_cast<float>(at->y))) continue;
        const float days = static_cast<float>(military_rules_ ? military_rules_->occupation_days : 30);
        const float share = std::clamp(static_cast<float>(o.days) / std::max(1.0f, days), 0.0f, 1.0f);
        const float bw = 26.0f * ps, bh = 4.0f * ps, x = static_cast<float>(at->x) - bw * 0.5f, y = static_cast<float>(at->y) + 10.0f * ps;
        renderer_->overlay_rect(x - ps, y - ps, bw + 2 * ps, bh + 2 * ps, kInkDark);
        renderer_->overlay_rect(x, y, bw, bh, render::Rgba{60, 50, 38, 230});
        renderer_->overlay_rect(x, y, bw * share, bh, nation_color(campaign_, o.tag));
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
        draw_war_markers();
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
            // Banner: a staff with the state's symbol, or its provisional mark when none is documented.
            const float staff_x = box.x0 + 5.0f * ps;
            renderer_->overlay_rect(staff_x, top, 1.5f * ps, feet - top, render::Rgba{70, 52, 34, 255});
            const auto sym = state_symbols_.find(a.owner);
            const float bw = 15.0f * ps, bh = 12.0f * ps;
            // Phase 2.12.1: the provisional mark (draw_symbol_box) when the state has no documented symbol.
            if (sym != state_symbols_.end()) {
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
    draw_war_markers();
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
        if (const sim::RebelMovement* m = sim::movement_of_side(st, a.owner)) {  // ED-3.2: an army of a revolt
            lines.push_back("Esercito ribelle " + std::to_string(a.id) + " · " + m->name);
            lines.push_back("In rivolta contro " + (campaign_->nation(m->state) ? campaign_->nation(m->state)->name : m->state) + " · " + sim::stage_name(m->stage));
        } else {
            lines.push_back("Esercito " + std::to_string(a.id) + " · " + (n ? n->name : a.owner));
        }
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
        // P1.1: what it got of what it needs at the last close of the month; below 100% it loses men.
        lines.push_back("Rifornimenti: " + std::to_string(a.supply_permille / 10) + "%" +
                        (a.supply_permille < 1000 ? " (logoramento: perde uomini ogni mese)" : ""));
        if (const auto g = army_group_size_.find(a.id); g != army_group_size_.end() && g->second > 1)
            lines.push_back("Con altri " + std::to_string(g->second - 1) + (g->second == 2 ? " esercito" : " eserciti") + " dello stesso Stato qui vicino: un clic e l'elenco nel pannello");
    } else if (cursor_on_map_ && hover_.province && render::thematic(mode_)) {
        lines = thematic_tooltip(*hover_.province);  // what the thematic map shows of this province
    } else if (cursor_on_map_ && hover_.province && (mode_ == render::MapMode::Political || mode_ == render::MapMode::Physical)) {
        // Phase 2.6: the province's model (game::province_view), the same as the panel's: name, whose, occupation,
        // development, armies, siege, terrain; a few short lines.
        lines = province_model(*hover_.province, tooltip_province_).tooltip;
        if (const auto siege = military_rules_ ? sim::siege_view(st, *military_rules_, world_->provinces[*hover_.province].id) : std::optional<sim::SiegeView>{}) {
            const auto name = [&](const std::string& tag) {
                const world::Nation* n = campaign_->nation(tag);
                return n ? n->name : tag;
            };
            for (std::string& l : lines)
                if (l.starts_with("Assedio: "))
                    l = "Assedio: " + std::to_string(siege->progress / 10) + "% (" + name(siege->besieger) + ", " + std::to_string(siege->days) + " giorni) · " +
                        sim::siege_phase_name(siege->phase);
        }
        if (province_panel_open_ && province_selected_ && *province_selected_ != *hover_.province) lines.push_back("Un clic: la sua scheda");
    }
    if (lines.empty()) return;
    // The tooltip component of src/ui (phase 2.4): the same style, scale and layer as every other tooltip; it stays in
    // the window and gives way to the interface's own.
    if (ui_) {
        ui::TooltipContent tip;
        tip.title = lines.front();
        tip.rows.assign(lines.begin() + 1, lines.end());
        ui_->cursor_tooltip(std::move(tip));
        return;
    }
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

bool Application::run_army_action(const std::string& action) {
    ++card_revision_;  // phase 2.9: what the national panel shows may change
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
    } else if (action == "quarters") {
        r = a.campaign.quarters ? sim::leave_quarters(st, a.id) : sim::enter_quarters(st, *military_rules_, *movement_graph_, a.id);
    } else if (action == "prepare_cold") {
        r = sim::prepare_campaign(st, *military_rules_, *movement_graph_, a.id, sim::CampaignPreparation::Cold);
    } else if (action == "prepare_heat") {
        r = sim::prepare_campaign(st, *military_rules_, *movement_graph_, a.id, sim::CampaignPreparation::Heat);
    } else if (action == "prepare_food") {
        r = sim::prepare_campaign(st, *military_rules_, *movement_graph_, a.id, sim::CampaignPreparation::Provisions);
    } else if (action == "pace") {
        const sim::MarchPace next = a.order.pace == sim::MarchPace::Ordinary ? sim::MarchPace::Forced : a.order.pace == sim::MarchPace::Forced ? sim::MarchPace::Rest : sim::MarchPace::Ordinary;
        r = sim::set_march_pace(st, *military_rules_, a.id, next);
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
        // P1: a group drawn as one: its armies, listed in the panel (the strongest first, the one selected).
        const auto g = army_group_ids_.find(it->second);
        selected_group_ = g != army_group_ids_.end() ? g->second : std::vector<std::uint64_t>{};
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
    ++card_revision_;
    if (!sim_ || !movement_graph_ || !military_rules_ || route_preview_to_.empty()) return false;
    const sim::ActionResult r = sim::order_move(sim_->state(), *military_rules_, *movement_graph_, selected_army_, route_preview_to_);
    notify(r.ok ? "Ordine dato: " + sim_->state().log.back().text : "Non possibile: " + r.reason);
    clear_route_preview();
    return r.ok;
}

}  // namespace aeternum::app

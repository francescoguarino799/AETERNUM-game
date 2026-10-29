// Armies as 3D miniatures on the map (docs/miniatures.md): models read once from
// assets/armies/models, formations from game::army_formation, one instanced
// pass for all the armies after the map's names, then the 2D parts (shadow,
// selection ring, strength plate) and the hit boxes. When the models cannot be
// loaded the 2D figures of army_ui.cpp are drawn instead, and the reason is
// written to the console.
#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <numbers>

#include "app/application.hpp"
#include "app/style.hpp"

namespace aeternum::app {

namespace {

constexpr float kElevation = 42.0f;  // degrees above the horizon the figures are seen from
constexpr float kMan = 1.8f;         // metres: a man's height, the unit of the screen sizes

render::Rgba nation_rgba(const world::Campaign* c, const std::string& tag) {
    const world::Nation* n = c ? c->nation(tag) : nullptr;
    return n ? render::Rgba{n->color[0], n->color[1], n->color[2], 255} : render::Rgba{120, 120, 120, 255};
}

bool inside(const game::ScreenBox& b, float x, float y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }

render::MiniMeshInput to_input(const game::MiniMesh& m) {
    render::MiniMeshInput in;
    for (const game::MiniPrimitive& p : m.primitives) {
        const game::MiniMaterial& mat = m.materials[static_cast<std::size_t>(p.material)];
        render::MiniMeshInput::Part part;
        part.positions = p.positions.data();
        part.normals = p.normals.data();
        part.uvs = p.uvs.empty() ? nullptr : p.uvs.data();
        part.vertices = p.positions.size() / 3;
        part.indices = p.indices.data();
        part.index_count = p.indices.size();
        part.color = mat.color;
        part.metallic = mat.metallic;
        part.roughness = mat.roughness;
        part.tint = mat.tint;
        part.texture_width = mat.texture_width;
        part.texture_height = mat.texture_height;
        part.texture = mat.texture.empty() ? nullptr : mat.texture.data();
        in.parts.push_back(part);
    }
    return in;
}

}  // namespace

void Application::load_miniatures() {
    if (minis_tried_) return;
    minis_tried_ = true;
    const std::filesystem::path dir = options_.root / "assets/armies/models";
    std::string error;
    mini_manifest_ = game::load_model_manifest(dir / "manifest.json", error);
    if (!mini_manifest_) {
        std::cerr << "miniatures: " << error << " (2D figures shown)\n";
        return;
    }
    minis_ = std::make_unique<render::MiniatureRenderer>();
    if (const std::string e = minis_->init(); !e.empty()) {
        std::cerr << "miniatures: " << e << " (2D figures shown)\n";
        minis_.reset();
        return;
    }
    for (const game::ModelEntry& entry : mini_manifest_->models) {
        auto model = game::read_gltf(dir / entry.file, entry.height, entry.yaw_degrees, error);
        if (!model) {
            std::cerr << "miniatures: " << entry.category << ": " << error << "\n";
            continue;
        }
        std::vector<int> handles;
        for (const game::MiniMesh& lod : model->lod) handles.push_back(minis_->add_mesh(to_input(lod)));
        if (std::find(handles.begin(), handles.end(), -1) != handles.end()) {
            std::cerr << "miniatures: " << entry.category << ": the GPU refused a mesh\n";
            continue;
        }
        model->category = entry.category;
        mini_meshes_[entry.category] = handles;
        mini_models_[entry.category] = std::move(*model);
    }
    // The bearer and the infantry are the least an army needs; cavalry falls back to infantry.
    minis_ready_ = mini_meshes_.count("standard_bearer") > 0 && mini_meshes_.count("infantry") > 0;
    if (!minis_ready_) std::cerr << "miniatures: models of the standard bearer or of the infantry missing (2D figures shown)\n";
    else std::cout << "miniatures: " << mini_meshes_.size() << " models loaded from " << dir.generic_string() << "\n";
}

// The figures of every army in view, as the simulation places them.
void Application::draw_armies_3d() {
    const sim::GameState& st = sim_->state();
    const float ps = pixel_scale_;
    const float w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    const double world_px = camera_->world_width() * camera_->pixels_per_unit();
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
    const game::FormationRules& rules = mini_manifest_->formation;
    const game::MiniDetail detail = game::mini_detail(camera_->pixels_per_unit() / ps);
    const float man_px = game::figure_pixels(camera_->pixels_per_unit() / ps, rules) * ps;
    const float ppm = man_px / kMan;
    const std::size_t lod = detail == game::MiniDetail::Near ? 0 : 1;
    const float se = std::sin(kElevation * std::numbers::pi_v<float> / 180.0f), ce = std::cos(kElevation * std::numbers::pi_v<float> / 180.0f);

    // How far the strategic standards have replaced the figures (game::strategic_blend).
    const float blend = game::strategic_blend(camera_->pixels_per_unit() / ps, rules);
    const float figures_alpha = 1.0f - blend;

    struct Placed {
        std::uint64_t id;
        float x, y, yaw;  // drawn position: the province's point, the stack offset, the march
        float px, py;     // province's point plus the march only (the standards stand there)
        game::Formation formation;
        game::ArmyFigures figures;
    };
    std::vector<Placed> placed;
    std::map<std::string, std::vector<std::uint64_t>> by_province;
    for (const auto& [id, a] : st.armies) by_province[a.province].push_back(id);
    for (const auto& [province, ids] : by_province) {
        const auto p = screen(province, w * 0.5f);
        if (!p) continue;
        // Armies of one province: rows of three, the second a little behind (game::stack_offsets).
        std::vector<Placed> here;
        std::vector<float> widths;
        for (const std::uint64_t id : ids) {
            const sim::Army& a = st.armies.at(id);
            Placed pl{id, 0, 0, 0, 0, 0, {}, game::army_figures(a)};
            pl.formation = game::army_formation(pl.figures, detail, rules);
            widths.push_back(2 * pl.formation.half_width * ppm);
            here.push_back(std::move(pl));
        }
        const std::vector<game::StackOffset> offsets = game::stack_offsets(widths, 5 * ps, std::max(8 * ps, man_px * 0.6f), 3);
        for (std::size_t k = 0; k < here.size(); ++k) {
            Placed& pl = here[k];
            const sim::Army& a = st.armies.at(pl.id);
            pl.px = static_cast<float>(p->x);
            pl.py = static_cast<float>(p->y);
            // On the march: between this province and the next, by the days already marched.
            float dx = 0, dy = 0;
            if (a.moving() && !a.order.next.empty()) {
                if (const auto next = screen(a.order.next, pl.px)) {
                    dx = static_cast<float>(next->x - p->x);
                    dy = static_cast<float>(next->y - p->y);
                    const int from = movement_graph_->index(a.province), to = movement_graph_->index(a.order.next);
                    const float t = game::leg_progress(a.order.days_marched, from >= 0 && to >= 0 ? movement_graph_->leg_days(from, to, a.km_per_day) : 0);
                    pl.px += dx * t;
                    pl.py += dy * t;
                }
            }
            pl.x = pl.px + offsets[k].dx;
            pl.y = pl.py + offsets[k].dy;
            pl.yaw = game::march_yaw(dx, dy, a.moving());
            if (pl.x + 60 * ps < 0 || pl.x - 60 * ps > w || pl.y + 60 * ps < hud_.top_bar.y1 || pl.y - 80 * ps > h) continue;
            placed.push_back(std::move(pl));
        }
    }
    auto side_colour = [&](const std::string& owner) -> std::optional<render::Rgba> {
        switch (game::army_side(st, st.player, owner)) {
            case game::ArmySide::Own: return style::kGoldBright;
            case game::ArmySide::Ally: return render::Rgba{96, 170, 150, 255};
            case game::ArmySide::Enemy: return render::Rgba{206, 58, 44, 255};
            case game::ArmySide::Other: return std::nullopt;
        }
        return std::nullopt;
    };
    auto faded = [](render::Rgba c, float a) {
        c.a = static_cast<std::uint8_t>(std::clamp(static_cast<float>(c.a) * a, 0.0f, 255.0f));
        return c;
    };
    army_hover_ = 0;
    army_group_size_.clear();

    if (figures_alpha > 0.01f) {
        // Ground under the figures: a soft shadow, and the selection as a gold ring.
        auto ellipse = [&](float cx, float cy, float rx, float ry, render::Rgba c, float ring) {
            constexpr int n = 28;
            for (int k = 0; k < n; ++k) {
                const float a0 = 2 * std::numbers::pi_v<float> * static_cast<float>(k) / n, a1 = 2 * std::numbers::pi_v<float> * static_cast<float>(k + 1) / n;
                if (ring > 0) renderer_->overlay_line(cx + rx * std::cos(a0), cy + ry * std::sin(a0), cx + rx * std::cos(a1), cy + ry * std::sin(a1), ring, c);
                else renderer_->overlay_triangle(cx, cy, cx + rx * std::cos(a0), cy + ry * std::sin(a0), cx + rx * std::cos(a1), cy + ry * std::sin(a1), c);
            }
        };
        for (const Placed& pl : placed) {
            const sim::Army& a = st.armies.at(pl.id);
            const float rx = pl.formation.half_width * ppm * 1.1f, ry = (pl.formation.front + pl.formation.back) * 0.5f * se * ppm * 1.1f;
            const float cy = pl.y + (pl.formation.front - pl.formation.back) * 0.5f * se * ppm;
            ellipse(pl.x, cy, rx * 0.85f, std::max(ry * 0.8f, 2 * ps), faded(render::Rgba{18, 14, 10, 55}, figures_alpha), 0);
            ellipse(pl.x, cy, rx * 0.6f, std::max(ry * 0.55f, 1.5f * ps), faded(render::Rgba{18, 14, 10, 45}, figures_alpha), 0);
            if (pl.id == selected_army_) ellipse(pl.x, cy, rx + 3 * ps, std::max(ry, 3 * ps) + 2 * ps, faded(style::kGoldBright, figures_alpha), 2.0f * ps);
            if (a.battle != 0) ellipse(pl.x, cy, rx + 2 * ps, std::max(ry, 3 * ps) + 1 * ps, faded(render::Rgba{200, 40, 32, 230}, figures_alpha), 2.0f * ps);
        }
        renderer_->flush_overlay();  // the ground first: the figures stand on it

        // Instances per category of figure; the formation turns with the army.
        std::map<std::string, std::vector<render::MiniInstance>> batches;
        struct Banner {
            render::MiniInstance at;
            std::string tag;
        };
        std::vector<Banner> banners;
        for (const Placed& pl : placed) {
            const sim::Army& a = st.armies.at(pl.id);
            render::Rgba tint = nation_rgba(campaign_, a.owner);
            tint = faded(tint, (a.retreating ? 170.0f / 255.0f : 1.0f) * figures_alpha);
            const float c = std::cos(pl.yaw), s = std::sin(pl.yaw);
            for (const game::FigureSlot& f : pl.formation.figures) {
                const float rx = c * f.x + s * f.z, rz = -s * f.x + c * f.z;
                render::MiniInstance inst{pl.x + rx * ppm, pl.y + rz * se * ppm, ppm, pl.yaw, tint};
                const std::string category = mini_meshes_.count(f.category) ? f.category : "infantry";
                batches[category].push_back(inst);
                if (f.category == "standard_bearer") banners.push_back({inst, a.owner});
            }
        }
        const float time = static_cast<float>(SDL_GetTicks()) / 1000.0f;
        minis_->begin(static_cast<int>(w), static_cast<int>(h), kElevation);
        for (const auto& [category, instances] : batches) {
            const auto& handles = mini_meshes_.at(category);
            minis_->draw(handles[std::min(lod, handles.size() - 1)], instances);
        }
        const auto bearer = mini_models_.find("standard_bearer");
        if (bearer != mini_models_.end() && bearer->second.has_banner) {
            // A smaller cloth than the model's: the standard marks the army without hiding the land.
            const std::array<float, 2> cloth{bearer->second.banner_size[0] * rules.banner_scale, bearer->second.banner_size[1] * rules.banner_scale};
            for (const Banner& b : banners) {
                gl::GLuint texture = 0;
                if (const auto sym = state_symbols_.find(b.tag); sym != state_symbols_.end() && sym->second.present && show_emblems_)
                    if (const EmblemTexture* t = emblem_texture(sym->second.file, false)) texture = t->texture;
                minis_->draw_banner(b.at, bearer->second.banner_origin, cloth, texture, time);
            }
        }
        minis_->end();
        renderer_->begin_overlay(static_cast<int>(w), static_cast<int>(h));  // the overlay's state again after the 3D pass

        // Strength under each formation, the side mark, the hit box over it.
        for (const Placed& pl : placed) {
            const sim::Army& a = st.armies.at(pl.id);
            const float rx = pl.formation.half_width * ppm;
            const float top = pl.y - 3.0f * ce * ppm - pl.formation.back * se * ppm * 0.2f;  // the lance tips
            const float feet = pl.y + pl.formation.front * se * ppm;
            const std::string strength = game::short_strength(pl.figures.men);
            const float size = (detail == game::MiniDetail::Far ? 10.5f : 11.5f) * ps;
            const float sw = ui_width(strength, size) + 9 * ps, plate_h = size + 4 * ps;
            const float px = pl.x - sw * 0.5f, py = feet + 2 * ps;
            renderer_->overlay_rect(px, py, sw, plate_h, faded(render::Rgba{20, 16, 11, 225}, figures_alpha));
            renderer_->overlay_rect(px, py, sw, 1.2f * ps, faded(nation_rgba(campaign_, a.owner), figures_alpha));
            if (const auto side = side_colour(a.owner)) renderer_->overlay_rect(px - 4 * ps, py + 2 * ps, 3 * ps, plate_h - 4 * ps, faded(*side, figures_alpha));
            ui_text(strength, px + 4.5f * ps, py + plate_h - 3.5f * ps, size, faded(a.battle != 0 ? style::kBad : style::kText, figures_alpha));
            if (a.moving())
                renderer_->overlay_triangle(px + sw + 2 * ps, py + 2 * ps, px + sw + 2 * ps, py + plate_h - 2 * ps, px + sw + 7 * ps, py + plate_h * 0.5f,
                                            faded(a.retreating ? style::kBad : style::kGold, figures_alpha));
            // The click reaches the figures while they are the main picture.
            if (blend < 0.5f) {
                const game::HitBox hb = game::army_hit_box(pl.x, top, py + plate_h, rx + 2 * ps, 11 * ps, 24 * ps);
                army_boxes_.push_back({{hb.x0, hb.y0, hb.x1, hb.y1}, pl.id});
            }
        }
    } else {
        renderer_->flush_overlay();
    }

    // Strategic zoom: one small standard per state and place, the armies close together summed.
    if (blend > 0.01f) {
        std::vector<game::MarkerInput> inputs;
        for (const Placed& pl : placed) {
            const sim::Army& a = st.armies.at(pl.id);
            inputs.push_back({pl.id, pl.px, pl.py, a.owner, pl.figures.men});
        }
        for (const game::MarkerGroup& g : game::group_markers(std::move(inputs), rules.group_radius * ps)) {
            const sim::Army& lead = st.armies.at(g.ids.front());
            const render::Rgba colour = nation_rgba(campaign_, g.owner);
            const float pole = 15 * ps, flag_w = 13 * ps, flag_h = 9 * ps;
            const float x = g.x, base = g.y, top = base - pole;
            bool selected = false, fighting = false, moving = false;
            for (const std::uint64_t id : g.ids) {
                const sim::Army& a = st.armies.at(id);
                selected = selected || id == selected_army_;
                fighting = fighting || a.battle != 0;
                moving = moving || a.moving();
            }
            renderer_->overlay_rect(x - 3.5f * ps, base - 1.5f * ps, 7 * ps, 3 * ps, faded(render::Rgba{20, 16, 11, 200}, blend));  // foot
            renderer_->overlay_rect(x - 0.7f * ps, top, 1.4f * ps, pole, faded(render::Rgba{52, 38, 24, 255}, blend));
            if (selected || fighting) {
                const render::Rgba edge = selected ? style::kGoldBright : render::Rgba{206, 48, 36, 255};
                renderer_->overlay_rect(x + 0.7f * ps - 1.4f * ps, top - 1.4f * ps, flag_w + 2.8f * ps, flag_h + 2.8f * ps, faded(edge, blend));
            }
            renderer_->overlay_rect(x + 0.7f * ps, top, flag_w, flag_h, faded(colour, blend));
            renderer_->overlay_triangle(x + 0.7f * ps + flag_w, top, x + 0.7f * ps + flag_w, top + flag_h, x + 0.7f * ps + flag_w + 4 * ps, top + flag_h * 0.5f,
                                        faded(colour, blend));  // swallowtail point of the pennant
            if (const auto side = side_colour(g.owner)) renderer_->overlay_rect(x + 0.7f * ps, top + flag_h, flag_w, 1.6f * ps, faded(*side, blend));
            std::string label = game::short_strength(g.men);
            if (g.ids.size() > 1) label += " ×" + std::to_string(g.ids.size());
            const float size = 10.5f * ps;
            const float lw = ui_width(label, size);
            renderer_->overlay_rect(x + 3 * ps, base - size - 2 * ps, lw + 6 * ps, size + 3 * ps, faded(render::Rgba{20, 16, 11, 200}, blend));
            ui_text(label, x + 6 * ps, base - 1.5f * ps, size, faded(fighting ? style::kBad : style::kText, blend));
            if (moving)
                renderer_->overlay_triangle(x + 9 * ps + lw, base - size, x + 9 * ps + lw, base - 1.5f * ps, x + 13 * ps + lw, base - size * 0.55f,
                                            faded(lead.retreating ? style::kBad : style::kGold, blend));
            if (blend >= 0.5f) {
                army_boxes_.push_back({{x - 6 * ps, top - 3 * ps, x + std::max(flag_w + 6 * ps, lw + 12 * ps), base + 3 * ps}, g.ids.front()});
                army_group_size_[g.ids.front()] = g.ids.size();
            }
        }
    }
    for (auto it = army_boxes_.rbegin(); it != army_boxes_.rend(); ++it)
        if (cursor_on_map_ && inside(it->first, mouse_x_, mouse_y_)) {
            army_hover_ = it->second;
            break;
        }
}

// A comparison of the figures (F8, script "gallery on"): every model with the same
// camera, light and scale over a plain ground, with its name and its detail levels.
void Application::draw_mini_gallery() {
    load_miniatures();
    const float w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    const float s = hud_.scale;
    renderer_->flush_overlay();  // over the interface already queued (the minimap's image would come after the panel)
    const game::ScreenBox panel{w * 0.08f, h * 0.12f, w * 0.92f, h * 0.88f};
    draw_ornate_frame(panel, style::kParchment, s);
    ui_text("Miniature degli eserciti", panel.x0 + 28 * s, panel.y0 + 44 * s, 28 * s, style::kWine, true);
    ui_text("stessa camera (" + std::to_string(static_cast<int>(kElevation)) + "° sull'orizzonte), stessa luce, stessa scala · F8: chiudi", panel.x0 + 28 * s,
            panel.y0 + 70 * s, 15 * s, style::kInkSoft);
    if (!minis_ready_) {
        ui_text("Modelli non caricati: vedi la console (docs/miniatures.md).", panel.x0 + 28 * s, panel.y0 + 120 * s, 18 * s, style::kBadInk);
        return;
    }
    static const char* const order[] = {"standard_bearer", "infantry", "cavalry", "artillery"};
    static const char* const names[] = {"Alfiere", "Fanteria", "Cavalleria", "Artiglieria"};
    const float cell = (panel.x1 - panel.x0 - 56 * s) / 4.0f;
    const float ground = panel.y1 - 120 * s;
    const float ppm = std::min(cell / 3.2f, (ground - panel.y0 - 110 * s) / 4.3f);
    const render::Rgba tint{120, 30, 26, 255};  // one state's colour for all, to compare the shapes
    for (int i = 0; i < 4; ++i) {
        const float cx = panel.x0 + 28 * s + cell * (static_cast<float>(i) + 0.5f);
        renderer_->overlay_rect(cx - cell * 0.42f, ground - 6 * s, cell * 0.84f, 12 * s, render::Rgba{150, 128, 92, 120});
    }
    renderer_->flush_overlay();
    minis_->begin(static_cast<int>(w), static_cast<int>(h), kElevation);
    const float time = static_cast<float>(SDL_GetTicks()) / 1000.0f;
    for (int i = 0; i < 4; ++i) {
        const auto it = mini_meshes_.find(order[i]);
        if (it == mini_meshes_.end()) continue;
        const float cx = panel.x0 + 28 * s + cell * (static_cast<float>(i) + 0.5f);
        const render::MiniInstance inst{cx, ground, ppm, 0.55f, tint};
        minis_->draw(it->second.front(), {inst});
        const game::MiniModel& m = mini_models_.at(order[i]);
        if (m.has_banner) minis_->draw_banner(inst, m.banner_origin, m.banner_size, 0, time);
    }
    minis_->end();
    renderer_->begin_overlay(static_cast<int>(w), static_cast<int>(h));
    for (int i = 0; i < 4; ++i) {
        const float cx = panel.x0 + 28 * s + cell * (static_cast<float>(i) + 0.5f);
        const auto it = mini_models_.find(order[i]);
        ui_text(names[i], cx - ui_width(names[i], 20 * s, true) * 0.5f, ground + 40 * s, 20 * s, style::kInk, true);
        if (it == mini_models_.end()) continue;
        std::string detail;
        for (const game::MiniMesh& lod : it->second.lod) detail += (detail.empty() ? "" : " / ") + std::to_string(lod.triangles());
        detail += " triangoli";
        ui_text(detail, cx - ui_width(detail, 13 * s) * 0.5f, ground + 62 * s, 13 * s, style::kInkSoft);
        const game::ModelEntry* e = mini_manifest_->find(order[i]);
        if (e && !e->playable) {
            const std::string note = "non reclutabile nel gioco";
            ui_text(note, cx - ui_width(note, 13 * s) * 0.5f, ground + 82 * s, 13 * s, style::kBadInk);
        }
    }
}

}  // namespace aeternum::app

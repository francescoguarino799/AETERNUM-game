// Armies as 3D miniatures on the map (docs/miniatures.md): models read once from
// assets/armies/models, formations from game::army_formation, one instanced
// pass for all the armies after the map's names, then the 2D parts (shadow,
// selection ring, strength plate) and the hit boxes. When the models cannot be
// loaded the 2D figures of army_ui.cpp are drawn instead, and the reason is
// written to the console.
#include <algorithm>
#include <array>
#include <functional>
#include <cmath>
#include <iostream>
#include <map>
#include <numbers>

#include "app/application.hpp"
#include "app/style.hpp"
#include "game/map_legibility.hpp"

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
        bool fighting = false, attacker = false;  // in a battle drawn in full (its side)
        bool compact = false;                     // P1: no free place for the figures: drawn as its standard
        int morale = 1000;                        // its side's morale, thousandths
        float scale = 1;                          // P1: smaller where a name needs the room (game::fit_clear)
        int men_shown = 0;                        // P1: its men, or the group's it leads
        std::size_t members = 1;                  // P1: armies drawn as this one
    };
    const float time = static_cast<float>(SDL_GetTicks()) / 1000.0f;

    // Battles and sieges in view that get a full scene (game::full_scenes): the two lines facing
    // each other; the city, the camp and the engines. The others keep the compact markers only.
    const game::WarSceneRules& war = mini_manifest_->war;
    std::map<std::string, game::BattleView> fields;                                // by province
    std::map<std::string, std::pair<sim::SiegeView, game::SiegeScene>> camps;      // by province
    std::map<std::string, sim::SiegeView> sieges;                                  // every siege in view (P1: their marks)
    if (military_rules_) {
        auto in_view = [&](const std::string& province) {
            const auto p = screen(province, w * 0.5f);
            return p && p->x > -200 * ps && p->x < w + 200 * ps && p->y > -200 * ps && p->y < h + 200 * ps;
        };
        std::vector<game::SceneCandidate> battle_candidates, siege_candidates;
        for (const auto& [id, b] : battles_seen_)
            if (in_view(b.province))
                battle_candidates.push_back({"battle:" + std::to_string(id), b.attacker.tag == st.player || b.defender.tag == st.player, b.attacker.men + b.defender.men});
        for (const auto& [province, o] : st.occupations) {
            if (!o.fortified || !in_view(province)) continue;
            if (auto v = sim::siege_view(st, *military_rules_, province)) {
                siege_candidates.push_back({"siege:" + province, v->besieger == st.player || v->holder == st.player, v->besiegers + v->garrison});
                sieges.emplace(province, std::move(*v));
            }
        }
        for (const std::string& key : game::full_scenes(battle_candidates, war.max_full_battles)) {
            const game::BattleView& b = battles_seen_.at(std::stoull(key.substr(7)));
            fields.emplace(b.province, b);
        }
        // Phase 2.15: the city and its engines only near, at the scale of a diorama; seen from afar they covered several
        // provinces. The compact marker of the siege stays at every zoom.
        if (detail != game::MiniDetail::Near) siege_candidates.clear();
        for (const std::string& key : game::full_scenes(siege_candidates, war.max_full_sieges)) {
            const sim::SiegeView& v = sieges.at(key.substr(6));
            camps.emplace(v.province, std::pair{v, game::siege_scene(v, military_rules_->sieges.phases, detail, war)});
        }
    }
    // P1 (PHASE_P1_SIEGE_CITY.md): a besieged city keeps clear of the names, the states' and every province's at this
    // zoom (drawn or not, so the city does not depend on what the armies leave free): first smaller in place, then moved
    // inside its own province, both up to a limit; where no place is free it gives way to the compact mark of the siege
    // (war_ui.cpp), which stays at every zoom. The scenes, the armies before their walls and the effects follow.
    const Uint64 t_layout = SDL_GetPerformanceCounter();
    const auto elapsed_ms = [](Uint64 from) { return static_cast<double>(SDL_GetPerformanceCounter() - from) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency()); };
    LegibilityStats stats;
    struct CampFit {
        float dx = 0, dy = 0, k = 1;
    };
    std::map<std::string, CampFit> camp_fit;
    game::BoxIndex state_names(64 * ps), all_names(64 * ps), scenes(64 * ps);
    for (const game::ScreenBox& b : state_label_boxes_) state_names.add(b), all_names.add(b);
    for (const auto& [province, b] : province_label_box_)  // the names on the screen only (the candidates are the world's)
        if (b.x1 > 0 && b.x0 < w && b.y1 > 0 && b.y0 < h) all_names.add(b);
    game::BoxIndex obstacles = all_names;  // the names, then every scene and mark placed: one index for the loops below
    std::uint64_t hash = 1469598103934665603ull;
    const auto mix = [&](std::uint64_t v) { hash = (hash ^ v) * 1099511628211ull; };
    stats.camps = static_cast<int>(camps.size());
    for (auto it = camps.begin(); it != camps.end();) {
        const std::string& province = it->first;
        const auto p = screen(province, w * 0.5f);
        if (!p) {
            ++it;
            continue;
        }
        // What stands on the ground: the walls and every piece of the camp (tents, engines), with the mark above the
        // walls; the dashed line of the encirclement is a thin line and may cross a name.
        const float sppm = ppm * war.structure_scale;
        game::FitRequest req;
        req.x = static_cast<float>(p->x), req.y = static_cast<float>(p->y);
        req.scaled = {-5.6f * sppm, -8.4f * ce * sppm, 5.6f * sppm, 5.0f * se * sppm};
        req.top_fixed = 14.0f * ps + 13.0f * ps;  // the siege mark above the walls (war_ui.cpp: radius 9 + 3, at a fixed size)
        for (const game::SceneProp& prop : it->second.second.props) {
            req.scaled.x0 = std::min(req.scaled.x0, prop.x * ppm - 2.0f * sppm);
            req.scaled.x1 = std::max(req.scaled.x1, prop.x * ppm + 2.0f * sppm);
            req.scaled.y0 = std::min(req.scaled.y0, prop.z * se * ppm - 6.0f * ce * sppm);
            req.scaled.y1 = std::max(req.scaled.y1, prop.z * se * ppm + 1.5f * se * sppm);
        }
        if (all_names.hits(game::fitted_box(req, {}))) ++stats.camp_hits_before;
        game::Fit fit;
        if (legibility_) {
            const std::uint32_t own = [&] {
                for (std::uint32_t i = 0; i < world_->provinces.size(); ++i)
                    if (world_->provinces[i].id == province) return i;
                return static_cast<std::uint32_t>(-1);
            }();
            // Inside its own province: the city's centre and the ground just in front of its walls (the camp is larger
            // than many provinces at this zoom: what must not leave the province is the city).
            const auto inside_province = [&](const game::ScreenBox& b, float x, float y) {
                for (const auto& [sx, sy] : {std::pair{x, y}, std::pair{x, y + (b.y1 - y) * 0.25f}}) {
                    const game::PickResult hit = query_->pick(to_lonlat(sx / ps, sy / ps));
                    if (!hit.province || *hit.province != own) return false;
                }
                return true;
            };
            const float height = req.scaled.y1 - req.scaled.y0;
            fit = game::fit_clear(req, obstacles, game::FitRules{{1.0f, 0.8f, 0.65f, 0.5f, 0.4f}, 1.6f * height, 3 * ps}, inside_province);
        }
        if (!fit.clear) {  // no room for the scene: the compact mark alone tells the siege
            ++stats.camps_fallback;
            stats.camp_lines.push_back(province + ": compact mark (no free place inside the province)");
            mix(std::hash<std::string>{}(province));
            it = camps.erase(it);
            continue;
        }
        const game::ScreenBox drawn = game::fitted_box(req, fit);
        scenes.add(drawn);
        obstacles.add(drawn);
        if (all_names.hits(drawn)) ++stats.camp_hits_after;
        ++stats.camps_full;
        if (fit.moved()) ++stats.camps_moved;
        if (fit.scale < 1) ++stats.camps_scaled;
        stats.camp_lines.push_back(province + ": scene, scale " + std::to_string(fit.scale).substr(0, 4) + ", moved " +
                                   std::to_string(static_cast<int>(std::lround(fit.dx))) + "," + std::to_string(static_cast<int>(std::lround(fit.dy))) + " px");
        camp_fit[province] = {fit.dx, fit.dy, fit.scale};
        mix(std::hash<std::string>{}(province) ^ static_cast<std::uint64_t>(std::lround(fit.dx * 4)) * 31 ^ static_cast<std::uint64_t>(std::lround(fit.dy * 4)) * 131 ^
            static_cast<std::uint64_t>(std::lround(fit.scale * 100)));
        ++it;
    }
    // P1: the compact mark of every siege drawn without its scene (war_ui.cpp: a disc of radius 12 above the province's
    // point) keeps clear of the names too, moved a little and only inside its province; the scenes set their own mark.
    // With the layout off it is only measured (the names it touches where war_ui.cpp puts it).
    for (const auto& [province, v] : sieges) {
        if (camps.count(province)) continue;
        const auto p = screen(province, w * 0.5f);
        if (!p) continue;
        game::FitRequest mark;
        mark.x = static_cast<float>(p->x), mark.y = static_cast<float>(p->y) - 30.0f * ps;  // war_ui.cpp's own place
        mark.scaled = {-13 * ps, -13 * ps, 13 * ps, 13 * ps};
        const auto own_province = [&](const game::ScreenBox&, float x, float y) {
            const game::PickResult hit = query_->pick(to_lonlat(x / ps, (y + 30.0f * ps) / ps));
            return hit.province && world_->provinces[*hit.province].id == province;
        };
        game::Fit fit;
        if (legibility_) fit = game::fit_clear(mark, obstacles, game::FitRules{{1.0f}, 90 * ps, 2 * ps}, own_province);  // a state name is two lines: up to 90 px
        const game::ScreenBox drawn = game::fitted_box(mark, fit);
        scenes.add(drawn);
        obstacles.add(drawn);
        if (all_names.hits(game::fitted_box(mark, {}))) ++stats.camp_hits_before;
        if (all_names.hits(drawn)) ++stats.camp_hits_after;
        if (legibility_) war_anchor_["siege:" + province] = {mark.x + fit.dx, mark.y + fit.dy};
    }
    stats.ms += elapsed_ms(t_layout);
    // Where a camp stands and its scale (the province's point when P1 did not move it).
    const auto camp_at = [&](const std::string& province) -> std::optional<geo::Vec2> {
        auto p = screen(province, w * 0.5f);
        if (const auto f = camp_fit.find(province); p && f != camp_fit.end()) p->x += f->second.dx, p->y += f->second.dy;
        return p;
    };
    const auto camp_k = [&](const std::string& province) {
        const auto f = camp_fit.find(province);
        return f == camp_fit.end() ? 1.0f : f->second.k;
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
        // Before a besieged city the armies stand in front of its walls; in a battle drawn in
        // full the two sides face each other (game::battle_field); others there stand aside.
        const auto field = fields.find(province);
        const auto camp = camps.find(province);
        const float camp_dy = camp != camps.end() ? camp->second.second.army_offset_z * se * ppm * camp_k(province) : 0.0f;
        const float camp_dx = camp != camps.end() ? camp_fit[province].dx : 0.0f, camp_shift_y = camp != camps.end() ? camp_fit[province].dy : 0.0f;
        std::map<std::uint64_t, game::FieldSlot> slots;
        if (field != fields.end()) {
            const game::BattleView& b = field->second;
            std::vector<float> depths[2];
            std::vector<std::uint64_t> order[2];
            for (int side = 0; side < 2; ++side)
                for (const std::uint64_t id : side == 0 ? b.attacker.armies : b.defender.armies)
                    for (const Placed& pl : here)
                        if (pl.id == id) {
                            depths[side].push_back(pl.formation.front + pl.formation.back);
                            order[side].push_back(id);
                        }
            const std::vector<game::FieldSlot> s = game::battle_field(depths[0], depths[1], war.battle_gap);
            for (std::size_t i = 0; i < order[0].size(); ++i) slots[order[0][i]] = s[i];
            for (std::size_t i = 0; i < order[1].size(); ++i) slots[order[1][i]] = s[order[0].size() + i];
        }
        for (std::size_t k = 0; k < here.size(); ++k) {
            Placed& pl = here[k];
            const sim::Army& a = st.armies.at(pl.id);
            pl.px = static_cast<float>(p->x) + camp_dx;
            pl.py = static_cast<float>(p->y) + camp_shift_y;
            pl.men_shown = pl.figures.men;
            if (const auto slot = slots.find(pl.id); slot != slots.end()) {
                const game::BattleView& b = field->second;
                pl.fighting = true;
                pl.attacker = a.owner == b.attacker.tag;
                pl.morale = pl.attacker ? b.attacker.morale_permille : b.defender.morale_permille;
                pl.x = pl.px + slot->second.x * ppm;
                pl.y = pl.py + slot->second.z * se * ppm + camp_dy;
                pl.yaw = slot->second.yaw;
                if (pl.x + 80 * ps < 0 || pl.x - 80 * ps > w || pl.y + 60 * ps < hud_.top_bar.y1 || pl.y - 80 * ps > h) continue;
                placed.push_back(std::move(pl));
                continue;
            }
            // On the march: between this province and the next, by the days already marched.
            float dx = 0, dy = 0;
            if (a.moving() && !a.order.next.empty()) {
                if (const auto next = screen(a.order.next, pl.px)) {
                    dx = static_cast<float>(next->x - p->x);
                    dy = static_cast<float>(next->y - p->y);
                    const int from = movement_graph_->index(a.province), to = movement_graph_->index(a.order.next);
                    // E4.1: under the environment the march knows the share of the leg it has done.
                    const float t = movement_graph_->time_model() ? static_cast<float>(std::min(a.order.leg_progress, sim::kLegWhole)) / static_cast<float>(sim::kLegWhole)
                                                                  : game::leg_progress(a.order.days_marched, from >= 0 && to >= 0 ? movement_graph_->leg_days(from, to, a.km_per_day) : 0);
                    pl.px += dx * t;
                    pl.py += dy * t;
                }
            }
            pl.x = pl.px + offsets[k].dx;
            pl.y = pl.py + offsets[k].dy + camp_dy + (field != fields.end() ? 4.0f * se * ppm : 0.0f);
            pl.yaw = game::march_yaw(dx, dy, a.moving());
            if (pl.x + 60 * ps < 0 || pl.x - 60 * ps > w || pl.y + 60 * ps < hud_.top_bar.y1 || pl.y - 80 * ps > h) continue;
            placed.push_back(std::move(pl));
        }
    }
    // P1 (PHASE_P1_ARMY_DENSITY.md): the formations keep clear of the states' names and of one another. Away from the
    // near zoom the formations of one state whose boxes touch are drawn as one, the strongest leading, its plate with
    // the sum and "×N"; a click on it picks the leader and lists the others in the army panel. Then each formation, the
    // pinned first (in a battle drawn in full: they stay), then the selected, then the strongest: smaller in place, then
    // moved a little, against the names, the cities and the formations already placed. Drawing only.
    const float plate_size = (detail == game::MiniDetail::Far ? 10.5f : 11.5f) * ps;
    const auto plate_text = [&](const Placed& pl) {
        std::string s = game::short_strength(pl.men_shown);
        if (pl.members > 1) s += " ×" + std::to_string(pl.members);
        return s;
    };
    const auto request = [&](const Placed& pl) {
        game::FitRequest r;
        r.x = pl.x, r.y = pl.y;
        const float rx = std::max(pl.formation.half_width * ppm * 1.1f, 6 * ps);
        const float feet = pl.formation.front * se * ppm;
        r.scaled = {-rx, -(3.0f * ce * ppm + pl.formation.back * se * ppm * 0.2f), rx, feet};
        const float sw = ui_width(plate_text(pl), plate_size) + 9 * ps;
        r.fixed = {-sw * 0.5f - 4 * ps, feet + 2 * ps, sw * 0.5f + 9 * ps, feet + 2 * ps + plate_size + 4 * ps};
        return r;
    };
    const Uint64 t_armies = SDL_GetPerformanceCounter();
    stats.armies = static_cast<int>(placed.size());
    army_group_ids_.clear();
    const float pole = 15 * ps, flag_w = 13 * ps, flag_h = 9 * ps;
    const auto standard_request = [&](float x, float base, int men, std::size_t count) {
        std::string label = game::short_strength(men);
        if (count > 1) label += " ×" + std::to_string(count);
        game::FitRequest r;
        r.x = x, r.y = base;
        r.scaled = {-6 * ps, -pole - 3 * ps, std::max(flag_w + 6 * ps, ui_width(label, 10.5f * ps) + 12 * ps), 3 * ps};
        return r;
    };
    // The strategic standards sum every army, whatever the figures do below (taken before the groups of figures).
    std::vector<game::MarkerInput> standard_inputs;
    if (blend > 0.01f)
        for (const Placed& pl : placed) standard_inputs.push_back({pl.id, pl.px, pl.py, st.armies.at(pl.id).owner, pl.figures.men});
    std::map<std::uint64_t, std::vector<std::uint64_t>> figure_groups, standard_groups;  // the click reaches one level
    if (figures_alpha > 0.01f) {
        if (legibility_ && detail != game::MiniDetail::Near) {
            std::vector<game::ClusterItem> items;
            items.reserve(placed.size());
            for (const Placed& pl : placed) {
                const sim::Army& a = st.armies.at(pl.id);
                items.push_back({pl.id, a.owner, game::fitted_box(request(pl), {}), pl.figures.men,
                                 pl.id == selected_army_ || pl.fighting || camps.count(a.province) > 0});
            }
            std::vector<Placed> leaders;
            for (const std::vector<std::size_t>& g : game::cluster_overlapping(items)) {
                Placed lead = placed[g.front()];
                if (g.size() > 1) {
                    std::vector<std::uint64_t>& ids = figure_groups[lead.id];
                    for (const std::size_t i : g) {
                        ids.push_back(placed[i].id);
                        if (i != g.front()) lead.men_shown += placed[i].figures.men;
                    }
                    lead.members = g.size();
                    ++stats.groups;
                    stats.grouped += static_cast<int>(g.size());
                }
                leaders.push_back(std::move(lead));
            }
            placed = std::move(leaders);
        }
        // Who is placed first: in battle, selected, then the strongest; the order of drawing stays the province's.
        std::vector<std::size_t> order(placed.size());
        for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
            const auto rank = [&](const Placed& p) { return p.fighting ? 0 : (p.id == selected_army_ ? 1 : 2); };
            if (rank(placed[a]) != rank(placed[b])) return rank(placed[a]) < rank(placed[b]);
            if (placed[a].men_shown != placed[b].men_shown) return placed[a].men_shown > placed[b].men_shown;
            return placed[a].id < placed[b].id;
        });
        game::BoxIndex blockers(64 * ps);
        for (const game::ScreenBox& b : state_names.boxes()) blockers.add(b);
        for (const game::ScreenBox& b : scenes.boxes()) blockers.add(b);
        for (const std::size_t i : order) {
            Placed& pl = placed[i];
            const game::FitRequest req = request(pl);
            if (state_names.hits(game::fitted_box(req, {}))) ++stats.label_hits_before;
            game::Fit fit;
            if (legibility_ && !pl.fighting) {
                const float size = std::max(req.scaled.x1 - req.scaled.x0, req.fixed.y1 - req.scaled.y0);
                fit = game::fit_clear(req, blockers, game::FitRules{{1.0f, 0.8f, 0.65f}, 0.6f * size, 2 * ps});
            }
            if (legibility_ && !fit.clear && !pl.fighting) {
                // Last step: the compact form, the standard of the strategic zoom at the formation's feet.
                const game::FitRequest sreq = standard_request(pl.x, pl.y, pl.men_shown, pl.members);
                const game::Fit sfit = game::fit_clear(sreq, blockers, game::FitRules{{1.0f}, 3.0f * pole, 2 * ps});
                if (sfit.clear) {
                    pl.compact = true;
                    pl.x += sfit.dx, pl.y += sfit.dy;
                    const game::ScreenBox drawn = game::fitted_box(sreq, sfit);
                    blockers.add(drawn);
                    if (state_names.hits(drawn)) ++stats.label_hits_after;
                    ++stats.compact;
                    mix(pl.id * 7919ull ^ static_cast<std::uint64_t>(std::lround(pl.x * 4)) * 31 ^ static_cast<std::uint64_t>(std::lround(pl.y * 4)) * 131);
                    continue;
                }
            }
            pl.x += fit.dx, pl.y += fit.dy, pl.scale = fit.scale;
            const game::ScreenBox drawn = game::fitted_box(req, fit);
            blockers.add(drawn);
            if (state_names.hits(drawn)) ++stats.label_hits_after;
            if (fit.scale < 1) ++stats.scaled;
            if (fit.moved()) ++stats.moved;
            if (!fit.clear) ++stats.unresolved;
            mix(pl.id * 2654435761ull ^ static_cast<std::uint64_t>(std::lround(pl.x * 4)) * 31 ^ static_cast<std::uint64_t>(std::lround(pl.y * 4)) * 131 ^
                static_cast<std::uint64_t>(std::lround(pl.scale * 100)) ^ pl.members << 40);
        }
        stats.drawn = static_cast<int>(placed.size());
    }
    stats.ms += elapsed_ms(t_armies);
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
            if (pl.compact) continue;  // P1: drawn as its standard
            const sim::Army& a = st.armies.at(pl.id);
            const float appm = man_px / kMan * pl.scale;  // P1: the army's own scale
            const float rx = pl.formation.half_width * appm * 1.1f, ry = (pl.formation.front + pl.formation.back) * 0.5f * se * appm * 1.1f;
            const float cy = pl.y + (pl.formation.front - pl.formation.back) * 0.5f * se * appm;
            ellipse(pl.x, cy, rx * 0.85f, std::max(ry * 0.8f, 2 * ps), faded(render::Rgba{18, 14, 10, 55}, figures_alpha), 0);
            ellipse(pl.x, cy, rx * 0.6f, std::max(ry * 0.55f, 1.5f * ps), faded(render::Rgba{18, 14, 10, 45}, figures_alpha), 0);
            if (pl.id == selected_army_) ellipse(pl.x, cy, rx + 3 * ps, std::max(ry, 3 * ps) + 2 * ps, faded(style::kGoldBright, figures_alpha), 2.0f * ps);
            if (a.battle != 0 && !pl.fighting) ellipse(pl.x, cy, rx + 2 * ps, std::max(ry, 3 * ps) + 1 * ps, faded(render::Rgba{200, 40, 32, 230}, figures_alpha), 2.0f * ps);
        }
        // The ground of a battle drawn in full: trampled earth, ringed half in the colours of
        // the side that came (left), half in those of the side that held (right).
        auto half_ring = [&](float cx, float cy, float rx, float ry, float from, render::Rgba c, float width) {
            constexpr int n = 16;
            for (int k = 0; k < n; ++k) {
                const float a0 = from + std::numbers::pi_v<float> * static_cast<float>(k) / n, a1 = from + std::numbers::pi_v<float> * static_cast<float>(k + 1) / n;
                renderer_->overlay_line(cx + rx * std::cos(a0), cy + ry * std::sin(a0), cx + rx * std::cos(a1), cy + ry * std::sin(a1), width, c);
            }
        };
        std::map<std::string, std::array<float, 4>> field_box;  // province -> x0, x1, top, centre y of its fighting armies
        for (const Placed& pl : placed) {
            if (!pl.fighting) continue;
            const std::string& province = st.armies.at(pl.id).province;
            auto it = field_box.try_emplace(province, std::array<float, 4>{1e9f, -1e9f, 1e9f, pl.y}).first;
            const float hw = pl.formation.half_width * ppm + pl.formation.front * ppm;
            it->second[0] = std::min(it->second[0], pl.x - hw);
            it->second[1] = std::max(it->second[1], pl.x + hw);
            it->second[2] = std::min(it->second[2], pl.y - 3.2f * ce * ppm);
        }
        for (const auto& [province, box] : field_box) {
            const game::BattleView& b = fields.at(province);
            const float cx = (box[0] + box[1]) * 0.5f, cy = box[3], rx = (box[1] - box[0]) * 0.55f, ry = std::max(3.0f * se * ppm, 6 * ps);
            const float stir = 0.5f + 0.5f * std::sin(time * 2.1f);
            ellipse(cx, cy, rx, ry, faded(render::Rgba{96, 74, 46, static_cast<std::uint8_t>(50 + 20 * stir)}, figures_alpha), 0);
            half_ring(cx, cy, rx + 2 * ps, ry + 2 * ps, std::numbers::pi_v<float> * 0.5f, faded(nation_rgba(campaign_, b.attacker.tag), 0.85f * figures_alpha), 2.0f * ps);
            half_ring(cx, cy, rx + 2 * ps, ry + 2 * ps, -std::numbers::pi_v<float> * 0.5f, faded(nation_rgba(campaign_, b.defender.tag), 0.85f * figures_alpha), 2.0f * ps);
        }
        // A besieged city: its shadow and the camp's, and the line of the encirclement (dashed,
        // in the besieger's colour) around the walls and the camp.
        for (const auto& [province, cs] : camps) {
            const auto p = camp_at(province);  // P1: where the city was placed
            const float cppm = ppm * camp_k(province);
            if (!p) continue;
            const float cx = static_cast<float>(p->x), cy = static_cast<float>(p->y), sppm = cppm * war.structure_scale;
            ellipse(cx, cy + 0.4f * se * sppm, 5.6f * sppm, 5.0f * se * sppm, faded(render::Rgba{18, 14, 10, 60}, figures_alpha), 0);
            for (const game::SceneProp& prop : cs.second.props)
                if (prop.category == "tent")
                    ellipse(cx + prop.x * cppm, cy + prop.z * se * cppm, 1.4f * sppm, 1.2f * se * sppm, faded(render::Rgba{18, 14, 10, 50}, figures_alpha), 0);
            const float rx = war.camp_radius * 1.25f * cppm, ry = war.camp_radius * 1.05f * se * cppm;
            const render::Rgba line = faded(nation_rgba(campaign_, cs.first.besieger), 0.55f * figures_alpha);
            constexpr int dashes = 36;
            for (int k = 0; k < dashes; k += 2) {
                const float a0 = 2 * std::numbers::pi_v<float> * static_cast<float>(k) / dashes, a1 = 2 * std::numbers::pi_v<float> * static_cast<float>(k + 1) / dashes;
                renderer_->overlay_line(cx + rx * std::cos(a0), cy + ry * std::sin(a0), cx + rx * std::cos(a1), cy + ry * std::sin(a1), 1.6f * ps, line);
            }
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
            if (pl.compact) continue;  // P1: drawn as its standard
            const sim::Army& a = st.armies.at(pl.id);
            const float appm = man_px / kMan * pl.scale;  // P1: the army's own scale
            render::Rgba tint = nation_rgba(campaign_, a.owner);
            tint = faded(tint, (a.retreating ? 170.0f / 255.0f : 1.0f) * figures_alpha);
            const float c = std::cos(pl.yaw), s = std::sin(pl.yaw);
            for (std::size_t i = 0; i < pl.formation.figures.size(); ++i) {
                const game::FigureSlot& f = pl.formation.figures[i];
                const float rx = c * f.x + s * f.z, rz = -s * f.x + c * f.z;
                render::MiniInstance inst{pl.x + rx * appm, pl.y + rz * se * appm, appm, pl.yaw, tint};
                if (pl.fighting && f.category != "standard_bearer") {
                    // The front rank strikes, the others brace (game::combat_pose): drawing only.
                    const bool front = f.z >= pl.formation.front - 1.1f;
                    const game::FigurePose pose = game::combat_pose(front, pl.attacker, time, static_cast<std::uint32_t>(pl.id * 131 + i), pl.morale);
                    inst.x += s * pose.lunge * appm;
                    inst.y += c * pose.lunge * se * appm;
                    inst.lean = pose.lean;
                    inst.lift = pose.lift;
                }
                const std::string category = mini_meshes_.count(f.category) ? f.category : "infantry";
                batches[category].push_back(inst);
                if (f.category == "standard_bearer") banners.push_back({inst, a.owner});
            }
        }
        // The fallen of the battles drawn in full, and of those just ended (fading): figures lying
        // on the field between the lines, as many as the share of men lost (game::fallen_figures).
        auto lay_fallen = [&](const game::BattleView& b, float fade) {
            const auto p = screen(b.province, w * 0.5f);
            if (!p) return;
            const auto camp = camps.find(b.province);
            const auto c = camp != camps.end() ? camp_at(b.province) : p;  // P1: the field moves with the city
            const float cx = static_cast<float>(c->x), cy = static_cast<float>(c->y) + (camp != camps.end() ? camp->second.second.army_offset_z * se * ppm * camp_k(b.province) : 0.0f);
            const int each = (war.max_fallen + 1) / 2;
            const int fa = game::fallen_figures(b.attacker.losses, b.attacker.engaged, each), fd = game::fallen_figures(b.defender.losses, b.defender.engaged, each);
            for (const game::Fallen& f : game::fallen_layout(b.id, fa, fd, war.battle_gap, 2.6f)) {
                render::MiniInstance inst{cx + f.x * ppm, cy + f.z * se * ppm, ppm, f.yaw,
                                          faded(nation_rgba(campaign_, f.attacker ? b.attacker.tag : b.defender.tag), 0.9f * fade * figures_alpha)};
                inst.roll = std::numbers::pi_v<float> * 0.5f;  // on its side
                inst.lift = 0.18f;
                batches["infantry"].push_back(inst);
            }
        };
        for (const auto& [province, b] : fields) lay_fallen(b, 1.0f);
        const std::uint64_t now_ms = SDL_GetTicks();
        for (const auto& [id, a] : aftermath_)
            if (!fields.count(a.last.province)) lay_fallen(a.last, std::clamp(1.0f - static_cast<float>(now_ms - a.ended_ms) / 6000.0f, 0.0f, 1.0f));
        // The scenery of the sieges drawn in full: the city in the holder's colours, the camp
        // and the engines in the besieger's, at the scale of a diorama (structure_scale).
        for (const auto& [province, cs] : camps) {
            const auto p = camp_at(province);  // P1: where the city was placed
            const float cppm = ppm * camp_k(province);
            if (!p) continue;
            const render::Rgba besieger = faded(nation_rgba(campaign_, cs.first.besieger), figures_alpha);
            const render::Rgba holder = faded(nation_rgba(campaign_, cs.first.holder), figures_alpha);
            for (const game::SceneProp& prop : cs.second.props) {
                if (!mini_meshes_.count(prop.category)) continue;  // a model not loaded: that piece is not drawn
                render::MiniInstance inst{static_cast<float>(p->x) + prop.x * cppm, static_cast<float>(p->y) + prop.z * se * cppm, cppm * war.structure_scale,
                                          prop.yaw, prop.besieger_colour ? besieger : holder};
                batches[prop.category].push_back(inst);
            }
        }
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
                if (show_emblems_)  // phase 2.12.1: the documented symbol, or the provisional mark (plain cloth only without emblems)
                    if (const EmblemTexture* t = state_mark(b.tag, false)) texture = t->texture;
                minis_->draw_banner(b.at, bearer->second.banner_origin, cloth, texture, time);
            }
        }
        minis_->end();
        renderer_->begin_overlay(static_cast<int>(w), static_cast<int>(h));  // the overlay's state again after the 3D pass

        // Effects of the full scenes, discreet and drawn only: the stones of the trebuchets in
        // flight and their dust on the walls, smoke over pressed or breached walls, dust over
        // the line where two armies meet. Where the markers stand (war_ui.cpp).
        auto puff = [&](float cx, float cy, float r, render::Rgba c) {
            constexpr int n = 10;
            for (int k = 0; k < n; ++k) {
                const float a0 = 2 * std::numbers::pi_v<float> * static_cast<float>(k) / n, a1 = 2 * std::numbers::pi_v<float> * static_cast<float>(k + 1) / n;
                renderer_->overlay_triangle(cx, cy, cx + r * std::cos(a0), cy + r * std::sin(a0), cx + r * std::cos(a1), cy + r * std::sin(a1), c);
            }
        };
        for (const auto& [province, cs] : camps) {
            const auto p = camp_at(province);  // P1: where the city was placed
            const float cppm = ppm * camp_k(province);
            if (!p) continue;
            const float cx = static_cast<float>(p->x), cy = static_cast<float>(p->y), sppm = cppm * war.structure_scale;
            const auto seed = static_cast<std::uint32_t>(std::hash<std::string>{}(province));
            if (cs.second.shooting) {
                std::uint32_t k = 0;
                for (const game::SceneProp& prop : cs.second.props) {
                    if (prop.category != "trebuchet") continue;
                    ++k;
                    const auto t = game::shot_phase(time, seed + 7919u * k, 4.2f);
                    if (!t) continue;
                    const float x0 = cx + prop.x * cppm, y0 = cy + prop.z * se * cppm - 6.0f * ce * sppm;
                    const float x1 = cx + (k % 2 == 0 ? 1.2f : -1.2f) * sppm, y1 = cy - 2.2f * ce * sppm;
                    const float lob = std::max(14.0f * ps, 3.5f * cppm);
                    const float x = x0 + (x1 - x0) * *t, y = y0 + (y1 - y0) * *t - lob * 4 * *t * (1 - *t);
                    puff(x, y, std::max(1.4f * ps, 0.22f * cppm), faded(render::Rgba{40, 34, 28, 230}, figures_alpha));
                    if (*t > 0.8f)
                        puff(x1, y1, (*t - 0.8f) * 5.5f * sppm, faded(render::Rgba{200, 188, 160, static_cast<std::uint8_t>(std::clamp(150.0f * (1 - *t) * 5, 0.0f, 150.0f))}, figures_alpha));
                }
            }
            if (cs.second.smoke)
                for (int k = 0; k < 3; ++k) {
                    const float t = std::fmod(time * 0.22f + static_cast<float>(k) / 3.0f, 1.0f);
                    const float x = cx + (static_cast<float>(k) - 1.0f) * 1.3f * sppm + std::sin(time * 0.7f + static_cast<float>(k)) * 0.4f * sppm;
                    const float y = cy - (2.0f + 6.0f * t) * ce * sppm;
                    puff(x, y, (0.7f + 1.6f * t) * sppm, faded(render::Rgba{70, 66, 62, static_cast<std::uint8_t>(120 * (1 - t))}, figures_alpha));
                }
            war_anchor_["siege:" + province] = {cx, cy - 8.4f * ce * sppm - 14.0f * ps};
        }
        for (const auto& [province, box] : field_box) {
            const float cx = (box[0] + box[1]) * 0.5f;
            for (int k = 0; k < 4; ++k) {
                const float t = std::fmod(time * 0.5f + static_cast<float>(k) * 0.25f, 1.0f);
                puff(cx + (static_cast<float>(k) - 1.5f) * 0.9f * ppm, box[3] - (0.3f + 1.2f * t) * ce * ppm, (0.3f + 0.6f * t) * ppm,
                     faded(render::Rgba{150, 128, 96, static_cast<std::uint8_t>(70 * (1 - t))}, figures_alpha));
            }
            war_anchor_["battle:" + std::to_string(fields.at(province).id)] = {cx, box[2] - 16.0f * ps};
        }

        // Strength under each formation, the side mark, the hit box over it.
        for (const Placed& pl : placed) {
            if (pl.compact) continue;  // P1: drawn as its standard
            const sim::Army& a = st.armies.at(pl.id);
            const float appm = man_px / kMan * pl.scale;  // P1: the army's own scale
            const float rx = pl.formation.half_width * appm;
            const float top = pl.y - 3.0f * ce * appm - pl.formation.back * se * appm * 0.2f;  // the lance tips
            const float feet = pl.y + pl.formation.front * se * appm;
            const std::string strength = plate_text(pl);  // P1: a group's sum and "×N"
            const float size = plate_size;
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
                if (pl.members > 1) army_group_size_[pl.id] = pl.members;
            }
        }
    } else {
        renderer_->flush_overlay();
    }

    // A small standard: the pennant in the state's colour on its pole, the strength (and "×N" for several armies) on a
    // plate; drawn at the strategic zoom and, P1, for a formation with no free place (its compact form).
    const auto draw_standard = [&](float x, float base, const std::string& owner, int men, const std::vector<std::uint64_t>& ids, float alpha, bool clickable) {
        const sim::Army& lead = st.armies.at(ids.front());
        const render::Rgba colour = nation_rgba(campaign_, owner);
        const float top = base - pole;
        bool selected = false, fighting = false, moving = false;
        for (const std::uint64_t id : ids) {
            const sim::Army& a = st.armies.at(id);
            selected = selected || id == selected_army_;
            fighting = fighting || a.battle != 0;
            moving = moving || a.moving();
        }
        renderer_->overlay_rect(x - 3.5f * ps, base - 1.5f * ps, 7 * ps, 3 * ps, faded(render::Rgba{20, 16, 11, 200}, alpha));  // foot
        renderer_->overlay_rect(x - 0.7f * ps, top, 1.4f * ps, pole, faded(render::Rgba{52, 38, 24, 255}, alpha));
        if (selected || fighting) {
            const render::Rgba edge = selected ? style::kGoldBright : render::Rgba{206, 48, 36, 255};
            renderer_->overlay_rect(x + 0.7f * ps - 1.4f * ps, top - 1.4f * ps, flag_w + 2.8f * ps, flag_h + 2.8f * ps, faded(edge, alpha));
        }
        renderer_->overlay_rect(x + 0.7f * ps, top, flag_w, flag_h, faded(colour, alpha));
        renderer_->overlay_triangle(x + 0.7f * ps + flag_w, top, x + 0.7f * ps + flag_w, top + flag_h, x + 0.7f * ps + flag_w + 4 * ps, top + flag_h * 0.5f,
                                    faded(colour, alpha));  // swallowtail point of the pennant
        if (const auto side = side_colour(owner)) renderer_->overlay_rect(x + 0.7f * ps, top + flag_h, flag_w, 1.6f * ps, faded(*side, alpha));
        std::string label = game::short_strength(men);
        if (ids.size() > 1) label += " ×" + std::to_string(ids.size());
        const float size = 10.5f * ps;
        const float lw = ui_width(label, size);
        renderer_->overlay_rect(x + 3 * ps, base - size - 2 * ps, lw + 6 * ps, size + 3 * ps, faded(render::Rgba{20, 16, 11, 200}, alpha));
        ui_text(label, x + 6 * ps, base - 1.5f * ps, size, faded(fighting ? style::kBad : style::kText, alpha));
        if (moving)
            renderer_->overlay_triangle(x + 9 * ps + lw, base - size, x + 9 * ps + lw, base - 1.5f * ps, x + 13 * ps + lw, base - size * 0.55f,
                                        faded(lead.retreating ? style::kBad : style::kGold, alpha));
        if (clickable) {
            army_boxes_.push_back({{x - 6 * ps, top - 3 * ps, x + std::max(flag_w + 6 * ps, lw + 12 * ps), base + 3 * ps}, ids.front()});
            if (ids.size() > 1) army_group_size_[ids.front()] = ids.size();
        }
    };
    // P1: the formations in their compact form, where their figures had no free place.
    if (figures_alpha > 0.01f)
        for (const Placed& pl : placed) {
            if (!pl.compact) continue;
            const auto g = figure_groups.find(pl.id);
            draw_standard(pl.x, pl.y, st.armies.at(pl.id).owner, pl.men_shown, g != figure_groups.end() ? g->second : std::vector<std::uint64_t>{pl.id}, figures_alpha,
                          blend < 0.5f);
        }

    // Strategic zoom: one small standard per state and place, the armies close together summed.
    if (blend > 0.01f) {
        game::BoxIndex standards(64 * ps);
        for (const game::ScreenBox& b : state_names.boxes()) standards.add(b);
        for (const game::MarkerGroup& g : game::group_markers(std::move(standard_inputs), rules.group_radius * ps)) {
            // P1: its box (pennant and plate) keeps clear of the states' names and of the standards already placed.
            const Uint64 t_fit = SDL_GetPerformanceCounter();
            const game::FitRequest req = standard_request(g.x, g.y, g.men, g.ids.size());
            if (state_names.hits(game::fitted_box(req, {}))) ++stats.label_hits_before;
            game::Fit fit;
            if (legibility_) fit = game::fit_clear(req, standards, game::FitRules{{1.0f}, 3.0f * pole, 2 * ps});
            standards.add(game::fitted_box(req, fit));
            if (state_names.hits(game::fitted_box(req, fit))) ++stats.label_hits_after;
            if (fit.moved()) ++stats.moved;
            if (!fit.clear) ++stats.unresolved;
            if (g.ids.size() > 1) standard_groups[g.ids.front()] = g.ids;
            mix(g.ids.front() * 40503ull ^ static_cast<std::uint64_t>(std::lround((g.x + fit.dx) * 4)) * 31 ^ static_cast<std::uint64_t>(std::lround((g.y + fit.dy) * 4)) * 131);
            stats.ms += elapsed_ms(t_fit);
            draw_standard(g.x + fit.dx, g.y + fit.dy, g.owner, g.men, g.ids, blend, blend >= 0.5f);
        }
    }
    army_group_ids_ = blend < 0.5f ? std::move(figure_groups) : std::move(standard_groups);  // the groups the click reaches
    for (auto it = army_boxes_.rbegin(); it != army_boxes_.rend(); ++it)
        if (cursor_on_map_ && inside(it->first, mouse_x_, mouse_y_)) {
            army_hover_ = it->second;
            break;
        }
    stats.hash = hash;
    legibility_stats_ = std::move(stats);
}

// A comparison of the figures (F8, script "gallery on"): every model with the same
// camera, light and scale over a plain ground, with its name and its detail levels.
// F8 again shows the scenery of the sieges (docs/military.md), a third time closes.
void Application::draw_mini_gallery() {
    load_miniatures();
    const float w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    const float s = hud_.scale;
    renderer_->flush_overlay();  // over the interface already queued (the minimap's image would come after the panel)
    const game::ScreenBox panel{w * 0.08f, h * 0.12f, w * 0.92f, h * 0.88f};
    draw_ornate_frame(panel, style::kParchment, s);
    const bool scenery = mini_gallery_page_ == 1;
    ui_text(scenery ? "Scenario degli assedi" : "Miniature degli eserciti", panel.x0 + 28 * s, panel.y0 + 44 * s, 28 * s, style::kWine, true);
    ui_text("stessa camera (" + std::to_string(static_cast<int>(kElevation)) + "° sull'orizzonte), stessa luce, stessa scala · F8: " +
                (scenery ? "chiudi" : "scenario degli assedi"),
            panel.x0 + 28 * s, panel.y0 + 70 * s, 15 * s, style::kInkSoft);
    if (!minis_ready_) {
        ui_text("Modelli non caricati: vedi la console (docs/miniatures.md).", panel.x0 + 28 * s, panel.y0 + 120 * s, 18 * s, style::kBadInk);
        return;
    }
    static const char* const figures[] = {"standard_bearer", "infantry", "cavalry", "artillery"};
    static const char* const figure_names[] = {"Alfiere", "Fanteria", "Cavalleria", "Artiglieria"};
    static const char* const structures[] = {"fortress", "fortress_breached", "tent", "trebuchet", "siege_tower"};
    static const char* const structure_names[] = {"Città", "Città, breccia", "Padiglione", "Trabucco", "Torre d'assedio"};
    const char* const* order = scenery ? structures : figures;
    const char* const* names = scenery ? structure_names : figure_names;
    const int count = scenery ? 5 : 4;
    const float cell = (panel.x1 - panel.x0 - 56 * s) / static_cast<float>(count);
    const float ground = panel.y1 - 120 * s;
    // Metres a cell must hold: a man with his lance, or a city (about 10 m wide, 7.5 m to the flag).
    const float ppm = scenery ? std::min(cell / 11.0f, (ground - panel.y0 - 110 * s) / 8.0f) : std::min(cell / 3.2f, (ground - panel.y0 - 110 * s) / 4.3f);
    const render::Rgba tint{120, 30, 26, 255};  // one state's colour for all, to compare the shapes
    for (int i = 0; i < count; ++i) {
        const float cx = panel.x0 + 28 * s + cell * (static_cast<float>(i) + 0.5f);
        renderer_->overlay_rect(cx - cell * 0.42f, ground - 6 * s, cell * 0.84f, 12 * s, render::Rgba{150, 128, 92, 120});
    }
    renderer_->flush_overlay();
    minis_->begin(static_cast<int>(w), static_cast<int>(h), kElevation);
    const float time = static_cast<float>(SDL_GetTicks()) / 1000.0f;
    for (int i = 0; i < count; ++i) {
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
    for (int i = 0; i < count; ++i) {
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

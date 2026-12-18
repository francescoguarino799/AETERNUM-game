// Atlas look of the game window (docs/world.md, reference image in
// docs/references/aeternum-world-map-reference.png): map labels from the data,
// top bar with the game date and the time controls, frame, compass rose and
// the parchment panel of the selected province. Everything here is drawn
// from real state: no number is shown for systems that do not exist yet.

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>

#include "app/application.hpp"
#include "map/text.hpp"

namespace aeternum::app {

namespace {

constexpr render::Rgba kGold{196, 160, 88, 255};
constexpr render::Rgba kGoldDim{150, 120, 66, 255};
constexpr render::Rgba kWine{120, 30, 26, 255};
constexpr render::Rgba kHaloLand{238, 226, 194, 150};
// State names: dark ink in small capitals with a light halo, readable on any political colour.
constexpr render::Rgba kStateLabel{40, 26, 18, 235};
constexpr render::Rgba kStateLabelHalo{244, 234, 208, 175};
// Ruler's name under a state's name: a quieter ink, smaller, only from a readable size.
constexpr render::Rgba kRulerLabel{92, 58, 40, 225};
constexpr float kRulerLabelFrom = 16.0f;  // state label size (px) from which the ruler's name is shown
constexpr float kRulerLabelMax = 13.0f;
constexpr render::Rgba kEmblemEdge{40, 26, 18, 200};  // around map flags
constexpr float kEmblemGap = 3.0f;  // between a map emblem and the name under it (logical pixels)

render::Rgba label_color(game::LabelKind kind) {
    switch (kind) {
        case game::LabelKind::Continent: return {66, 44, 28, 205};
        case game::LabelKind::Ocean: return {200, 190, 160, 205};
        case game::LabelKind::Sea: return {186, 178, 152, 195};
        case game::LabelKind::Range: return {98, 62, 38, 215};
        case game::LabelKind::Desert: return {120, 82, 44, 210};
        case game::LabelKind::Province: return {40, 30, 22, 225};
        case game::LabelKind::SeaZone: return {226, 232, 222, 225};
    }
    return {0, 0, 0, 255};
}

}  // namespace

void Application::load_fonts() {
    map_font_ = std::make_unique<render::FontAtlas>();
    ui_font_ = std::make_unique<render::FontAtlas>();
    const auto dir = options_.root / "assets/fonts";
    // Phase 2.11: the letters IM FELL lacks (Vietnamese names: "Đại Việt") from Source Sans 3 instead of folded to
    // ASCII, at IM FELL's heights (render/font.hpp).
    render::FontOptions caps;
    caps.fallback = dir / "SourceSans3-Regular.ttf";
    caps.small_caps = true;
    if (const std::string e = map_font_->load(dir / "IMFeENsc28P.ttf", 48.0f, caps); !e.empty()) {
        std::cerr << "AETERNUM: " << e << " (map labels disabled)\n";
    }
    render::FontOptions roman;
    roman.fallback = dir / "SourceSans3-Regular.ttf";
    if (const std::string e = ui_font_->load(dir / "IMFeENrm28P.ttf", 40.0f, roman); !e.empty()) {
        std::cerr << "AETERNUM: " << e << " (debug font used)\n";
    }
}

void Application::update_borders() {
    if (mode_ == render::MapMode::Political && political_) {
        // International borders follow the holders (docs/political-map.md).
        renderer_->set_group_borders(political_->borders(), *projection_);
        return;
    }
    const world::Campaign* campaign = campaign_ ? &*campaign_ : nullptr;
    const auto keys = game::group_keys(*world_, campaign, false);
    renderer_->set_group_borders(game::group_borders(edges_, keys), *projection_);
}

float Application::ui_width(const std::string& text, float size, bool caps) const {
    const render::FontAtlas* font = caps ? map_font_.get() : ui_font_.get();
    if (font != nullptr && font->loaded()) return font->measure(text, size);
    return render::MapRenderer::measure_text({map::ascii_fold(text)}, size / 12.0f)[0];
}

float Application::ui_text(const std::string& text, float x, float baseline, float size, render::Rgba color, bool caps) {
    const render::FontAtlas* font = caps ? map_font_.get() : ui_font_.get();
    if (font != nullptr && font->loaded()) {
        renderer_->overlay_font_text(*font, text, x, baseline, size, 0.0f, color);
        return font->measure(text, size);
    }
    renderer_->overlay_text(x, baseline - size * 0.8f, {map::ascii_fold(text)}, size / 12.0f, color);
    return ui_width(text, size, caps);
}

// Geographic labels and, on the political map, the names of the states
// (docs/political-map.md). Everything goes through one greedy placement, so a
// state name never covers another label, and nothing is drawn under the
// panels. State anchors are cached (refresh_state_labels); only their size and
// screen position are computed here.
void Application::draw_map_labels() {
    if (!map_font_ || !map_font_->loaded()) return;
    const double ppd = camera_->pixels_per_unit() / pixel_scale_;
    const float w = static_cast<float>(camera_->viewport_width());
    const float h = static_cast<float>(camera_->viewport_height());
    const double world_px = camera_->world_width() * camera_->pixels_per_unit();
    const bool political = mode_ == render::MapMode::Political && options_.state_labels && !state_anchors_.empty();
    const std::vector<game::LabelCandidate> candidates = game::label_candidates(*world_, ppd, mode_ == render::MapMode::Seas);
    struct Draw {
        const render::FontAtlas* font;
        std::vector<std::string> lines;
        float x_centre, y_top, size, tracking, line_height;
        render::Rgba color, halo;
        gl::GLuint emblem = 0;  // heraldic emblem above the name (states only)
        float emblem_w = 0, emblem_h = 0;
        bool framed = false;
        std::string ruler_of{};  // the name of this state's ruler (its tooltip on hover)
        bool state_name = false;  // armies may cover it in part, never hide it (phase 2.4)
    };
    const Uint64 t_build = SDL_GetPerformanceCounter();
    label_boxes_.clear();
    label_priority_.clear();
    province_label_box_.clear();  // P1: where each province's name goes, drawn or not (a besieged city keeps clear of it)
    state_label_boxes_.clear();
    std::vector<Draw> draws;
    draws.reserve(candidates.size() + state_anchors_.size());
    const float margin = 12.0f * pixel_scale_;
    // Every surface of the interface (phase 2.4): the bars, panels, legends and windows drawn in the last frame, the
    // panels of the start screen, the national panel and the prototype's; the armies are markers.
    std::vector<game::ScreenBox> panels = frame_blockers_;
    panels.insert(panels.end(), label_blockers_.begin(), label_blockers_.end());
    for (const game::ScreenBox& b : {card_drawn_ ? card_box_ : game::ScreenBox{0, 0, 0, 0}, legend_box_, rml_panel_box_}) panels.push_back(b);
    std::vector<game::ScreenBox> markers;
    markers.reserve(army_boxes_.size());
    for (const auto& [ab, id] : army_boxes_) markers.push_back(ab);
    auto blocked = [&](const game::ScreenBox& b, bool state_name) { return !game::label_fits(b, w, h, margin, panels, markers, state_name); };
    auto on_screen = [&](geo::LonLat at) {
        geo::Vec2 p = to_screen(at);
        // East-west wrap: the copy of the label that is on screen.
        while (p.x < 0 && world_px > 0) p.x += world_px;
        while (p.x > w && world_px > 0) p.x -= world_px;
        return p;
    };
    auto add = [&](Draw d, double priority, const std::string& province = {}) {
        float widest = 0;
        for (const std::string& l : d.lines) widest = std::max(widest, d.font->measure(l, d.size, d.tracking));
        widest = std::max(widest, d.emblem_w);
        const float height = d.size + d.line_height * static_cast<float>(d.lines.size() - 1);
        const float above = d.emblem ? d.emblem_h + kEmblemGap * pixel_scale_ : 0.0f;
        const game::ScreenBox box{d.x_centre - widest * 0.5f, d.y_top - above, d.x_centre + widest * 0.5f, d.y_top + height};
        if (!province.empty()) province_label_box_[province] = box;
        if (blocked(box, d.state_name)) return;
        label_boxes_.push_back(box);
        label_priority_.push_back(priority);
        draws.push_back(std::move(d));
    };
    for (const game::LabelCandidate& c : candidates) {
        // On the political map the states' names take the place of the continents'.
        if (political && c.kind == game::LabelKind::Continent) continue;
        const geo::Vec2 p = on_screen(c.at);
        const bool on_land = c.kind == game::LabelKind::Continent || c.kind == game::LabelKind::Range ||
                             c.kind == game::LabelKind::Desert || c.kind == game::LabelKind::Province;
        const render::FontAtlas* font = c.kind == game::LabelKind::Province ? ui_font_.get() : map_font_.get();
        const float size = c.size * pixel_scale_;
        add(Draw{font, {c.text}, static_cast<float>(p.x), static_cast<float>(p.y) - size * 0.5f, size, c.tracking * pixel_scale_, 0,
                 label_color(c.kind), on_land ? kHaloLand : render::Rgba{0, 0, 0, 0}},
            c.priority, c.province);
    }
    if (political) {
        // Name widths depend only on the text: measured once, then scaled.
        const game::MeasureText measure = [&](const std::string& text, float size) {
            auto [it, fresh] = label_width_cache_.try_emplace(text, 0.0f);
            if (fresh) it->second = map_font_->measure(text, 100.0f);
            return it->second * size / 100.0f;
        };
        for (const game::StateLabelAnchor& a : state_anchors_) {
            const game::StateLabelLayout layout = game::layout_state_label(a, ppd, measure);
            if (!layout.visible) continue;
            const geo::Vec2 p = on_screen(a.at);
            const float size = layout.size * pixel_scale_;
            const float line_height = size * 1.08f;
            const float height = size + line_height * static_cast<float>(layout.lines.size() - 1);
            // Emblem above the name, only on the main part of the state and only
            // once the name is large enough (game::map_emblem_height).
            gl::GLuint emblem = 0;
            heraldry::Fit fit;
            bool framed = false;
            if (show_emblems_ && a.primary) {
                const bool selected = state_.open && a.tag == state_.owner;
                const float eh = game::map_emblem_height(layout.size, selected) * pixel_scale_;
                const auto symbol = state_symbols_.find(a.tag);
                if (eh > 0 && symbol != state_symbols_.end() && symbol->second.present) {
                    if (const EmblemTexture* t = emblem_texture(symbol->second.file, selected)) {
                        emblem = t->texture;
                        fit = heraldry::fit_image(t->width, t->height, eh * 1.6f, eh);
                        framed = symbol->second.framed;
                    }
                }
            }
            const float block = height + (emblem ? fit.height + kEmblemGap * pixel_scale_ : 0.0f);
            const float name_top = static_cast<float>(p.y) - block * 0.5f + (block - height);
            add(Draw{map_font_.get(), layout.lines, static_cast<float>(p.x), name_top, size,
                     layout.tracking * pixel_scale_, line_height, kStateLabel, kStateLabelHalo, emblem, fit.width, fit.height, framed, {}, true},
                layout.priority);
            // The ruler's short name under the main label, once the name is large enough to
            // carry it (docs/rulers.md). A label of its own, placed after the states' names:
            // where there is no room it is left out, never drawn over anything.
            if (sim_ && a.primary && layout.size >= kRulerLabelFrom) {
                const std::string ruler = game::ruler_identity(sim_->state(), a.tag).short_name;
                if (!ruler.empty()) {
                    const float rs = std::min(kRulerLabelMax, layout.size * 0.5f) * pixel_scale_;
                    add(Draw{ui_font_.get(), {ruler}, static_cast<float>(p.x), name_top + height + 2.0f * pixel_scale_, rs, 0, 0, kRulerLabel, kStateLabelHalo,
                             0, 0, 0, false, a.tag},
                        layout.priority * 0.25);
                }
            }
        }
    }
    placed_label_boxes_.clear();
    state_name_draws_.clear();
    ruler_label_boxes_.clear();
    ruler_hover_.clear();
    const Uint64 t_place = SDL_GetPerformanceCounter();
    const std::vector<std::size_t> kept = game::place_labels(label_boxes_, label_priority_, 6.0f * pixel_scale_);
    const Uint64 t_draw = SDL_GetPerformanceCounter();
    const auto ms = [](Uint64 a, Uint64 b) { return static_cast<double>(b - a) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency()); };
    label_build_ms_ = ms(t_build, t_place);
    label_place_ms_ = ms(t_place, t_draw);
    label_count_ = kept.size();
    for (const std::size_t k : kept) {
        const Draw& d = draws[k];
        placed_label_boxes_.push_back(label_boxes_[k]);
        if (d.state_name) state_label_boxes_.push_back(label_boxes_[k]);  // P1: no army or city covers them
        if (!d.ruler_of.empty()) {
            const game::ScreenBox& b = label_boxes_[k];
            ruler_label_boxes_.emplace_back(b, d.ruler_of);
            if (cursor_on_map_ && mouse_x_ >= b.x0 && mouse_x_ <= b.x1 && mouse_y_ >= b.y0 && mouse_y_ <= b.y1) ruler_hover_ = d.ruler_of;
        }
        if (d.emblem) {
            const float ex = d.x_centre - d.emblem_w * 0.5f, ey = d.y_top - kEmblemGap * pixel_scale_ - d.emblem_h;
            if (d.framed) {
                const float e = pixel_scale_;  // shapes are drawn before images: the edge stays behind
                renderer_->overlay_rect(ex - e, ey - e, d.emblem_w + 2 * e, d.emblem_h + 2 * e, kEmblemEdge);
            }
            renderer_->overlay_image(d.emblem, ex, ey, d.emblem_w, d.emblem_h);
        }
        for (std::size_t i = 0; i < d.lines.size(); ++i) {
            const float lw = d.font->measure(d.lines[i], d.size, d.tracking);
            const float baseline = d.y_top + d.size * 0.78f + d.line_height * static_cast<float>(i);
            // Phase 2.5: the names of states are written after the armies (draw_state_names), so a column of
            // miniatures never covers a name; the other labels stay under them.
            if (d.state_name) state_name_draws_.push_back({d.font, d.lines[i], d.x_centre - lw * 0.5f, baseline, d.size, d.tracking, d.color, d.halo});
            else renderer_->overlay_font_text(*d.font, d.lines[i], d.x_centre - lw * 0.5f, baseline, d.size, d.tracking, d.color, d.halo);
        }
    }
    label_draw_ms_ = ms(t_draw, SDL_GetPerformanceCounter());  // queueing the glyphs; the GPU draws them with the overlay
}

void Application::draw_state_names() {
    for (const StateNameDraw& d : state_name_draws_) renderer_->overlay_font_text(*d.font, d.text, d.x, d.baseline, d.size, d.tracking, d.color, d.halo);
    state_name_draws_.clear();
}

void Application::refresh_state_labels() {
    state_anchors_.clear();
    capital_markers_.clear();
    provinces_held_.clear();
    if (!campaign_ || !political_ || !query_) return;
    state_anchors_ = game::state_label_anchors(*campaign_, *world_, *political_, *query_);
    // Capital markers and the size of each state change with holders, not with the camera.
    capital_markers_ = game::capital_markers(*campaign_, *world_);
    for (const auto& [id, s] : campaign_->provinces) ++provinces_held_[s.owner];
    refresh_state_symbols();
}

void Application::refresh_state_symbols() {
    state_symbols_.clear();
    if (!campaign_) return;
    // ED-3.4: the symbol of each state's current heraldic version (the registry's, an original composition, a
    // provisional mark); without a game running, the registry's.
    const sim::GameState* game = sim_ ? &sim_->state() : nullptr;
    for (const world::Nation& n : campaign_->nations) {
        game::CardSymbol& symbol = state_symbols_[n.tag];
        symbol = game::state_symbol(heraldry_ ? &*heraldry_ : nullptr, game, n.tag, n.entity_id);
        symbol.tag = n.tag;  // phase 2.12.1: the provisional mark's colour
    }
    if (game) heraldry_revision_ = game->heraldry.revision;
}

void Application::draw_frame() {
    const float w = static_cast<float>(camera_->viewport_width());
    const float h = static_cast<float>(camera_->viewport_height());
    const float b = 7.0f * pixel_scale_;
    const render::Rgba band{30, 24, 18, 245};
    renderer_->overlay_rect(0, 0, w, b, band);
    renderer_->overlay_rect(0, h - b, w, b, band);
    renderer_->overlay_rect(0, 0, b, h, band);
    renderer_->overlay_rect(w - b, 0, b, h, band);
    const float line = 1.2f * pixel_scale_;
    // Double gold rule inside the band.
    for (const float inset : {b, b + 3.0f * pixel_scale_}) {
        const render::Rgba c = inset == b ? kGold : kGoldDim;
        renderer_->overlay_line(inset, inset, w - inset, inset, line, c);
        renderer_->overlay_line(inset, h - inset, w - inset, h - inset, line, c);
        renderer_->overlay_line(inset, inset, inset, h - inset, line, c);
        renderer_->overlay_line(w - inset, inset, w - inset, h - inset, line, c);
    }
    // Corner ornaments: small gold lozenges.
    const float r = 7.0f * pixel_scale_;
    for (const auto& [cx, cy] : {std::pair{b, b}, std::pair{w - b, b}, std::pair{b, h - b}, std::pair{w - b, h - b}}) {
        renderer_->overlay_triangle(cx - r, cy, cx, cy - r, cx + r, cy, kGold);
        renderer_->overlay_triangle(cx - r, cy, cx, cy + r, cx + r, cy, kGold);
        renderer_->overlay_triangle(cx - r * 0.45f, cy, cx, cy - r * 0.45f, cx + r * 0.45f, cy, kWine);
        renderer_->overlay_triangle(cx - r * 0.45f, cy, cx, cy + r * 0.45f, cx + r * 0.45f, cy, kWine);
    }
}

void Application::draw_compass(float cx, float cy, float r) {
    const float ps = pixel_scale_;
    // Ring.
    constexpr int kSegments = 72;
    for (int i = 0; i < kSegments; ++i) {
        const float a0 = static_cast<float>(i) / kSegments * 2.0f * std::numbers::pi_v<float>;
        const float a1 = static_cast<float>(i + 1) / kSegments * 2.0f * std::numbers::pi_v<float>;
        for (const float rr : {r * 0.78f, r * 0.84f}) {
            renderer_->overlay_line(cx + rr * std::cos(a0), cy + rr * std::sin(a0), cx + rr * std::cos(a1), cy + rr * std::sin(a1),
                                    (rr == r * 0.78f ? 1.0f : 1.6f) * ps, kGoldDim);
        }
    }
    // Sixteen points: long cardinal, medium intercardinal, short in between.
    for (int k = 0; k < 16; ++k) {
        const float a = static_cast<float>(k) * std::numbers::pi_v<float> / 8.0f - std::numbers::pi_v<float> / 2.0f;
        const float len = k % 4 == 0 ? r : (k % 2 == 0 ? r * 0.66f : r * 0.42f);
        const float half = (k % 4 == 0 ? 0.13f : 0.10f) * r;
        const float tx = cx + len * std::cos(a), ty = cy + len * std::sin(a);
        const float lx = cx + half * std::cos(a - std::numbers::pi_v<float> / 2.0f);
        const float ly = cy + half * std::sin(a - std::numbers::pi_v<float> / 2.0f);
        const float rx = cx + half * std::cos(a + std::numbers::pi_v<float> / 2.0f);
        const float ry = cy + half * std::sin(a + std::numbers::pi_v<float> / 2.0f);
        const bool major = k % 4 == 0;
        renderer_->overlay_triangle(cx, cy, lx, ly, tx, ty, major ? kGold : kGoldDim);
        renderer_->overlay_triangle(cx, cy, rx, ry, tx, ty, major ? render::Rgba{70, 52, 30, 255} : render::Rgba{58, 46, 30, 255});
    }
    renderer_->overlay_rect(cx - 2 * ps, cy - 2 * ps, 4 * ps, 4 * ps, kWine);
    if (map_font_ && map_font_->loaded()) {
        const float size = 14.0f * ps;
        const char* letters[] = {"N", "E", "S", "O"};
        for (int k = 0; k < 4; ++k) {
            const float a = static_cast<float>(k) * std::numbers::pi_v<float> / 2.0f - std::numbers::pi_v<float> / 2.0f;
            const float lw = map_font_->measure(letters[k], size);
            renderer_->overlay_font_text(*map_font_, letters[k], cx + (r + 9 * ps) * std::cos(a) - lw * 0.5f,
                                         cy + (r + 9 * ps) * std::sin(a) + size * 0.35f, size, 0.0f, kGold);
        }
    }
}

}  // namespace aeternum::app

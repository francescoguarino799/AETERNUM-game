// The interface components (src/ui; phases 2.2b and 2.2C, docs/reports/gui/PHASE_2_2C_REPORT.md) in the game.
// One ui::Context for the main menu and the game (phase 2.3: the menu, its pages and the pause are drawn with it): events
// go to it first; on the map what it draws is replayed over the native HUD at the end of draw_hud. Its scale is the one
// interface scale: display content scale × the player's preference.
// Since phase 2.7 the national panel is drawn only with it (draw_state_card_ui): the native panel and the
// --ui-components flag are gone.
#include <algorithm>
#include <cctype>
#include <iostream>

#include "app/application.hpp"
#include "app/commands.hpp"
#include "game/court_view.hpp"
#include "game/emblems.hpp"
#include "game/hud.hpp"
#include "ui/components.hpp"
#include "ui/sdl_input.hpp"

namespace aeternum::app {

void Application::load_ui() {
    ui_.reset();
    if (shortcuts_.commands().empty()) {
        if (const std::string c = register_game_commands(shortcuts_); !c.empty()) std::cerr << "AETERNUM: key conflicts: " << c << "\n";
    }
    const auto root = options_.root;
    if (const std::string e = ui_theme_.load(root / "assets/ui/theme/tokens.json"); !e.empty()) {
        std::cerr << "AETERNUM: " << e << " (interface components off)\n";
        return;
    }
    if (const std::string e = ui_fonts_.load(ui_theme_, root); !e.empty()) {
        std::cerr << "AETERNUM: " << e << " (interface components off)\n";
        return;
    }
    if (const std::string e = ui_icons_.load(root / "assets/ui/icons/lucide.json"); !e.empty()) {
        std::cerr << "AETERNUM: " << e << " (icons drawn as boxes)\n";
    } else if (const std::string more = ui_icons_.add(root / "assets/ui/icons/aeternum.json"); !more.empty()) {
        std::cerr << "AETERNUM: " << more << " (the project's own icons drawn as boxes)\n";  // phase 2.9
    }
    ui_scale_.set_steps(ui_theme_.user_scale_steps());
    ui_scale_.set_user(static_cast<float>(options_.ui_scale_percent) / 100.0f);
    // The ornament of panels and modals: generated from the theme, twice the corner size for sharp corners at 200%.
    if (ornament_.texture == 0) {
        constexpr int kSize = 64, kSlice = 24;
        const auto pixels = ui::ornament_pixels(ui_theme_, kSize, kSlice);
        ornament_ = ui::Ornament{render::MapRenderer::create_image_texture(kSize, kSize, pixels.data()), kSize, kSlice, 12.0f};
    }
    ui_ = std::make_unique<ui::Context>(ui_theme_, ui_fonts_, ui_icons_.size() > 0 ? &ui_icons_ : nullptr);
    ui_->set_shortcuts(&shortcuts_);
    // Phase 2.14: the text fields copy and paste through the system clipboard.
    ui_->get_clipboard = [] {
        char* s = SDL_GetClipboardText();
        std::string text = s != nullptr ? s : "";
        SDL_free(s);
        return text;
    };
    ui_->set_clipboard = [](const std::string& text) { (void)SDL_SetClipboardText(text.c_str()); };
    ui_->on_cue = [this](std::string_view cue) { play_cue(std::string(cue)); };  // phase 2.14: the components' sounds
    if (ornament_.valid()) ui_->set_ornament(ornament_);
}

bool Application::ui_handle(const SDL_Event& event) {
    if (!ui_ || editing()) return false;  // phase 2.14: the start screen too is on the components
    const auto e = ui::event_from_sdl(event, pixel_scale_);
    if (!e) return false;
    const bool taken = ui_->handle(*e);
    if (taken && event.type == SDL_EVENT_MOUSE_BUTTON_UP) dragging_ = false;
    if (taken && event.type == SDL_EVENT_MOUSE_MOTION) cursor_on_map_ = false;  // no province hover under a component
    // Phase 2.4: the native surfaces of the HUD (bars, legends, journal, army and war panels, help, F3, the national
    // panel) are areas of the same router (register_native_surfaces). What it takes over them never reaches the map;
    // it goes to their own handlers.
    if (taken && shell_.scene() == Scene::Map && e->type != ui::Event::Type::KeyDown) {
        const ui::Hit* h = ui_->router().at(e->x / ui_->scale(), e->y / ui_->scale());
        const bool native = (h != nullptr && h->id.starts_with("native.")) || ui_->pressed_on().starts_with("native.");
        if (native) native_surface_event(event);
    }
    return taken;
}

void Application::register_native_surfaces() {
    if (!ui_) return;
    ui::Context& c = *ui_;
    const float s = c.scale();
    const ui::Layer was = c.layer();
    c.set_layer(ui::Layer::Hud);  // under every component: a component drawn over a native surface wins
    const auto add = [&](const std::string& id, const game::ScreenBox& b) {
        if (b.x1 > b.x0 && b.y1 > b.y0) c.block(id, ui::Rect{b.x0 / s, b.y0 / s, (b.x1 - b.x0) / s, (b.y1 - b.y0) / s});
    };
    for (std::size_t i = 0; i < hud_blockers_.size(); ++i) add("native.hud." + std::to_string(i), hud_blockers_[i]);
    for (std::size_t i = 0; i < panel_blockers_.size(); ++i) add("native.panel." + std::to_string(i), panel_blockers_[i]);
    c.set_layer(was);
}

void Application::native_surface_event(const SDL_Event& event) {
    switch (event.type) {
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            dragging_ = false;
            drag_moved_ = false;
            drag_start_x_ = event.button.x;
            drag_start_y_ = event.button.y;
            const float px = event.button.x * pixel_scale_, py = event.button.y * pixel_scale_;
            if (event.button.button == SDL_BUTTON_LEFT && px >= hud_.minimap.x0 && px <= hud_.minimap.x1 && py >= hud_.minimap.y0 && py <= hud_.minimap.y1) {
                minimap_drag_ = true;  // the minimap moves the view while pressed
                minimap_jump(px, py);
            }
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP:
            dragging_ = false;
            if (minimap_drag_) {
                minimap_drag_ = false;
                break;
            }
            if (event.button.button != SDL_BUTTON_LEFT) break;
            // The handlers of the surfaces, in the order the map used to try them; none of them selects a province.
            if (hud_click(event.button.x, event.button.y)) break;
            break;
        case SDL_EVENT_MOUSE_MOTION:
            mouse_x_ = event.motion.x * pixel_scale_;
            mouse_y_ = event.motion.y * pixel_scale_;
            cursor_on_map_ = false;
            if (minimap_drag_) minimap_jump(mouse_x_, mouse_y_);
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            break;
        default: break;
    }
}

void Application::ui_begin_frame() {
    if (!ui_) return;
    // The display's content scale (pixel density and the system's scale), times the player's preference.
    const float display = window_ != nullptr ? SDL_GetWindowDisplayScale(window_) : 0.0f;
    ui_scale_.set_display(display > 0 ? display : pixel_scale_);
    ui_->set_reduced_motion(!animations_);  // phase 2.14: «Riduci animazioni»
    ui_->begin_frame(static_cast<float>(camera_->viewport_width()), static_cast<float>(camera_->viewport_height()), ui_scale_.effective(),
                     static_cast<double>(SDL_GetTicksNS()) / 1e9);
}

void Application::ui_end_frame() {
    if (!ui_) return;
    renderer_->flush_overlay();  // the components cover the native HUD drawn so far
    ui::RendererCanvas canvas(*renderer_, ui_fonts_, ui_->scale());
    ui_->end_frame(canvas);
    sync_text_input();  // phase 2.13: the system's text input while a text field has the focus
}

bool Application::ui_element_centre(const std::string& id, float& x, float& y) const {
    if (!ui_) return false;
    const auto box = ui_->box(id);
    if (!box) return false;
    // Logical units to framebuffer pixels to window coordinates.
    x = (box->x + box->w * 0.5f) * ui_->scale() / pixel_scale_;
    y = (box->y + box->h * 0.5f) * ui_->scale() / pixel_scale_;
    return true;
}

namespace {

// The actions that cannot be undone ask first (phase 2.7): a declaration of war, the court leaving the capital, the
// devastation of a province.
bool irreversible(const std::string& id) {
    return id.rfind("war:", 0) == 0 || id.rfind("war451:declare:", 0) == 0 || id == "war45:flee" || id.rfind("war45:scorch:", 0) == 0 || id.rfind("war45:confirm_scorch", 0) == 0;
}

std::string capital_first(std::string t) {
    if (!t.empty()) t[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(t[0])));
    return t;
}

std::string value_of(const std::string& line) {
    const auto at = line.find(": ");
    return at == std::string::npos ? line : line.substr(at + 2);
}

}  // namespace

// The national panel (phase 2.7: the only one; the native drawing of panel_ui.cpp is gone). A side panel of src/ui with
// the same view model as before (prepare_state_card) and the same action path (run_card_button): header with the
// state's emblem and its territory drawn from the map, tabs, a scrolling page; on the overview the court of the
// simulation, the key facts, the dataset's description and the relations as emblems that open the other state.
void Application::draw_state_card_ui() {
    card_drawn_ = false;
    panel_profile_ = PanelProfile{};
    game::StateCard card;
    std::vector<std::string> titles;
    int tab = 0;
    if (!ui_ || !prepare_state_card(card, titles, tab)) return;
    const Uint64 t_header = SDL_GetPerformanceCounter();  // phase 2.9: the parts of the panel's time (panel_profile_)
    const auto ms_from = [](Uint64 from) { return static_cast<double>(SDL_GetPerformanceCounter() - from) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency()); };
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const float s = c.scale();
    const ui::Rect vp = c.viewport();

    // The side panel: under the top bar, on the right; its width the player's (dragging its edge), between the
    // panel limits of the tokens; it slides in and out with the panel's animation.
    const float top = hud_.panel.y0 / s, bottom = hud_.panel.y1 / s;
    ui::SidePanelSpec spec;
    spec.title = card.title;
    // The kind of state, then the form of government, unless the second already says the first.
    const auto lower = [](std::string text) {
        for (char& ch : text) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return text;
    };
    spec.subtitle = card.government.empty() || lower(card.government).find(lower(card.subtitle)) != std::string::npos
                        ? (card.government.empty() ? card.subtitle : card.government)
                        : card.subtitle + " · " + card.government;
    spec.min_width = t.size("panel.min");
    spec.max_width = t.size("panel.max");
    spec.default_width = std::clamp(vp.w * t.size("panel.share_min") * 1.08f, spec.min_width, spec.max_width);
    spec.close_command = "game.back";
    spec.offset = (1.0f - panel_slide_.eased()) * (spec.max_width + 40.0f);
    game::CardSymbol symbol;
    if (card.is_state) {
        // ED-3.4: the symbol of the state's current heraldic version (the same as the map and every list).
        if (const auto known = state_symbols_.find(card.tag); known != state_symbols_.end()) symbol = known->second;
        else symbol = game::card_symbol(heraldry_ ? &*heraldry_ : nullptr, card.entity);
        // Phase 2.12.1: the documented symbol, or the provisional mark (the caption under the map says which).
        if (const EmblemTexture* image = state_mark(card.tag, true); image != nullptr && image->texture != 0 && (bench_skip_ & kSkipEmblem) == 0) {
            spec.emblem = image->texture;
            spec.emblem_plate = symbol_plate(card.tag);  // phase 2.12.2
            spec.emblem_aspect = image->height > 0 ? static_cast<float>(image->width) / static_cast<float>(image->height) : 1.5f;
        }
    }
    c.set_layer(ui::Layer::Panel);
    const ui::SidePanel panel = ui::side_panel(c, "card", ui::Rect{0, top, vp.w, bottom - top}, spec);
    // The political colour, a thin band along the top: the state at a glance.
    c.fill(ui::Rect{panel.frame.x + 3, panel.frame.y + 3, panel.frame.w - 6, 3}, ui::Rgba{card.color[0], card.color[1], card.color[2], 255});
    card_box_ = {panel.frame.x * s, panel.frame.y * s, (panel.frame.x + panel.frame.w) * s, (panel.frame.y + panel.frame.h) * s};
    card_drawn_ = true;
    if (panel.closed) {
        close_state_card();
        return;
    }
    if (panel.collapsed) return;

    ui::Rect body = panel.body;
    panel_profile_.header = ms_from(t_header);
    const Uint64 t_page = SDL_GetPerformanceCounter();
    const float gap = t.size("space.3");
    // The state's territory, drawn from the map itself (refresh_offscreen_maps), with the emblem's caption under it.
    if (card.is_state && card_map_texture_ != 0 && card_map_key_.rfind(card.tag + "/", 0) == 0) {
        const float h = std::clamp(body.h * 0.16f, 56.0f, 110.0f);
        const ui::Rect strip = ui::take_top(body, h, t.size("space.1"));
        if ((bench_skip_ & kSkipTerritory) == 0) c.image(card_map_texture_, strip, 0.92f);  // phase 2.8: the benchmark can leave it out
        c.frame(strip, 1, t.color("line.subtle"));
    }
    if (card.is_state && !symbol.caption.empty()) {
        const float h = c.line_height(ui::Face::Ui, t.size("font.xs"));
        const ui::Rect line = ui::take_top(body, h, t.size("space.2"));
        ui::label(c, line, symbol.caption + (symbol.status.empty() ? std::string() : " · " + symbol.status),
                  ui::text_style(c, ui::Face::Ui, "font.xs", symbol.present ? "text.secondary" : "status.warning"), "card.symbol");
    }
    // Tabs: those that fit, the others under "Altre".
    const ui::Rect tabs_rect = ui::take_top(body, t.size("control.standard"), gap);
    const ui::TabBarResult tabs = ui::tab_bar(c, "card.tabs", titles, tab, ui::Rect{panel.frame.x + 2, tabs_rect.y, panel.frame.w - 4, tabs_rect.h}, "Altre");
    if (tabs.clicked >= 0 && tabs.clicked != tab && state_.open) {
        state_.tab = card_shown_.tab = tabs.clicked;
        card_tab_request_.clear();
        c.state("card.page").scroll = 0;
    }

    // The page: on the overview the court, the key facts, the description and the relations; elsewhere the tab's
    // actions, then its sections.
    const bool overview = card.is_state && tab == 0;
    const game::CardTab* page = overview ? nullptr : &card.tabs[static_cast<std::size_t>(tab - (card.is_state ? 1 : 0))];
    const std::vector<game::CardAction> no_actions;
    const std::vector<game::CardAction>& actions = page != nullptr ? page->actions : no_actions;
    const std::optional<game::CourtView> court =
        overview && sim_ && dynasty_rules_ ? std::optional<game::CourtView>(game::court_view(sim_->state(), *dynasty_rules_, card.tag)) : std::nullopt;
    struct Fact {
        const char* icon;
        std::string label, value;
        bool missing;
    };
    std::vector<Fact> facts;
    std::vector<game::RelationMark> marks;
    const game::CardRow* description = nullptr;
    if (overview) {
        for (const game::CardRow& f : card.facts) {
            const std::string label = f.label == "Territorio discontinuo" ? "Territorio" : f.label;
            const char* icon = label == "Capitale" ? "nav.government" : (label == "Province" ? "hud.provinces" : "minimap.map");
            facts.push_back({icon, label, f.value + (f.note.empty() ? "" : " (" + f.note + ")"), f.missing});
        }
        for (const auto& [label, icon] : {std::pair{"Forma di governo", "hud.stability"}, std::pair{"Religione", "nav.society"}, std::pair{"Cultura", "nav.society"}})
            if (const game::CardRow* r = game::find_row(card, label)) facts.push_back({icon, label, r->value, r->missing});
        if (sim_) {
            for (const game::Indicator& ind : game::strategic_indicators(sim_->state(), economy_rules_ ? &*economy_rules_ : nullptr, card.tag)) {
                if (ind.icon == game::IndicatorIcon::Treasury) facts.push_back({"hud.treasury", "Tesoro", ind.value + " ducati, " + ind.delta + " al mese", false});
                if (ind.icon == game::IndicatorIcon::Army) facts.push_back({"hud.army", "Esercito", ind.title, false});
                if (ind.icon == game::IndicatorIcon::Wars && ind.value != "0") facts.push_back({"hud.wars", "Guerre", ind.tooltip, false});
            }
        }
        if (const game::CardRow* d = game::find_row(card, "Descrizione"); d && !d->missing) description = d;
        if (campaign_) marks = game::relation_marks(*campaign_, card.tag);
    }

    // Text sizes of the design system: section titles 20, values 16, labels and notes 14.
    const float body_size = t.size("font.md"), note_size = t.size("font.sm");
    const float lh = c.line_height(ui::Face::Ui, body_size), note_lh = c.line_height(ui::Face::Ui, note_size);
    const float label_w = std::clamp(body.w * 0.38f, 120.0f, 200.0f), chart_h = 96.0f;
    const float button_h = t.size("control.standard"), button_pad = t.size("space.4");
    const ui::TextStyle head_style = ui::text_style(c, ui::Face::UiBold, "font.lg", "text.gold");
    const ui::TextStyle label_style = ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary");
    const float head_h = c.line_height(ui::Face::UiBold, head_style.size, "title") + t.size("space.1");
    // One pass to measure, one to draw, with the same arithmetic.
    const auto lay = [&](const ui::Rect& area, float offset, bool draw) {
        float y = area.y - offset;
        const auto visible = [&](float y0, float h) { return y0 + h >= area.y && y0 <= area.y + area.h; };
        const auto heading = [&](const std::string& title) {
            if (draw && visible(y, head_h)) {
                ui::label(c, ui::Rect{area.x, y, area.w, head_h}, title, head_style);
                c.fill(ui::Rect{area.x, y + head_h - 1, area.w, 1}, t.color("line.subtle"));
            }
            y += head_h + t.size("space.1");
        };
        // A paragraph: the lines of `text` in one face and colour.
        const auto paragraph_at = [&](float x, float w, const std::string& text, ui::Face face, float size, const char* color) {
            const float plh = c.line_height(face, size, face == ui::Face::Historic ? "title" : "body");
            for (const std::string& line : c.wrap(face, size, text, w)) {
                if (draw && visible(y, plh)) c.text(face, size, line, x, c.centred_baseline(face, size, y, plh), t.color(color));
                y += plh;
            }
        };
        // A label and its value, the value wrapped in the column after the label.
        const auto fact_line = [&](float x, float w, const std::string& label, const std::string& value, bool missing) {
            if (value.empty()) return;
            const float lw = std::min(label_w, w * 0.4f);
            const auto lines = c.wrap(ui::Face::Ui, body_size, value, w - lw);
            const float h = lh * static_cast<float>(std::max<std::size_t>(1, lines.size())) + t.size("space.1");
            if (draw && visible(y, h)) {
                ui::label(c, ui::Rect{x, y, lw - t.size("space.2"), lh}, label, label_style);
                float vy = y;
                for (const std::string& l : lines) {
                    c.text(ui::Face::Ui, body_size, l, x + lw, c.centred_baseline(ui::Face::Ui, body_size, vy, lh), t.color(missing ? "text.disabled" : "text.primary"));
                    vy += lh;
                }
            }
            y += h;
        };
        if (overview) {
            // Who governs (docs/rulers.md, docs/dynasties.md): the court of the simulation, else the scenario's record.
            if (court && court->present && court->ruler) {
                const game::PersonView& ruler = *court->ruler;
                const game::RulerIdentity& id = ruler.identity;
                heading(ruler.title.empty() ? std::string("Sovrano") : capital_first(ruler.title));
                paragraph_at(area.x, area.w, id.full_name, ui::Face::Historic, t.size("font.xl"), "text.primary");
                y += t.size("space.1");
                fact_line(area.x, area.w, "Età", value_of(id.age), false);
                fact_line(area.x, area.w, "Religione", value_of(id.religion), false);
                fact_line(area.x, area.w, "Cultura", value_of(id.culture), false);
                fact_line(area.x, area.w, "Regno", ruler.reign, false);
                fact_line(area.x, area.w, "Casata", ruler.house, false);
                for (const auto& [name, what] : ruler.traits) fact_line(area.x, area.w, "Tratto", name + ": " + what, false);
                paragraph_at(area.x, area.w, id.origin, ui::Face::Ui, note_size, ruler.historical ? "text.secondary" : "status.warning");
                y += gap;
                if (court->heir) {
                    // The heir, set in from a thin gold rule, with his place in the line.
                    const game::PersonView& heir = *court->heir;
                    const float top0 = y, ex = area.x + t.size("space.4"), ew = area.w - t.size("space.4");
                    paragraph_at(ex, ew, "Erede · 1° nella linea di successione", ui::Face::UiBold, note_size, "text.gold");
                    paragraph_at(ex, ew, heir.name, ui::Face::Historic, t.size("font.lg"), "text.primary");
                    paragraph_at(ex, ew, heir.relation + " · " + heir.age + " · " + heir.house, ui::Face::Ui, note_size, "text.secondary");
                    std::string traits;
                    for (const auto& [name, what] : heir.traits) traits += (traits.empty() ? "" : ", ") + name;
                    if (!traits.empty()) paragraph_at(ex, ew, "Tratti: " + traits, ui::Face::Ui, note_size, "text.secondary");
                    paragraph_at(ex, ew, heir.origin, ui::Face::Ui, note_size, heir.historical ? "text.secondary" : "status.warning");
                    if (draw && visible(top0, y - top0)) c.fill(ui::Rect{area.x + 2, top0 + 2, 2, y - top0 - 4}, t.color("accent.gold", 0.7f));
                } else {
                    paragraph_at(area.x, area.w, court->no_heir, ui::Face::Ui, note_size, "text.secondary");
                }
                y += gap;
            } else if (court && court->present && court->government) {
                // No ruler: a council, a vacancy, a contest, or no one identified in the sources.
                const game::RulerIdentity& g = *court->government;
                heading("Governo");
                paragraph_at(area.x, area.w, g.full_name, ui::Face::Historic, t.size("font.xl"), "text.primary");
                if (!g.title.empty()) paragraph_at(area.x, area.w, capital_first(g.title), ui::Face::Ui, body_size, "text.secondary");
                if (!g.origin.empty()) paragraph_at(area.x, area.w, g.origin, ui::Face::Ui, note_size, "text.secondary");
                y += gap;
            } else if (!card.head.rows.empty()) {
                // No game running: the scenario's record.
                heading(card.head.title);
                for (const game::CardRow& r : card.head.rows) {
                    if (r.label == "Nome") {
                        paragraph_at(area.x, area.w, r.value, ui::Face::Historic, t.size(r.missing ? "font.lg" : "font.xl"), r.missing ? "text.secondary" : "text.primary");
                        if (!r.note.empty()) paragraph_at(area.x, area.w, r.note, ui::Face::Ui, note_size, "text.secondary");
                    } else if (r.label == "Certezza") {
                        paragraph_at(area.x, area.w, r.value, ui::Face::Ui, note_size, "text.secondary");
                    } else {
                        fact_line(area.x, area.w, r.label, r.value + (r.missing && !r.note.empty() ? " (" + r.note + ")" : ""), r.missing);
                    }
                }
                y += gap;
            }
            // Key facts in two columns, each with its sign.
            heading("Dati principali");
            const float col_w = (area.w - gap) * 0.5f, icon = t.size("icon.sm");
            for (std::size_t i = 0; i < facts.size(); i += 2) {
                const float top0 = y;
                float lowest = top0;
                for (std::size_t k = i; k < std::min(i + 2, facts.size()); ++k) {
                    const Fact& f = facts[k];
                    const float fx = area.x + static_cast<float>(k - i) * (col_w + gap);
                    const auto lines = c.wrap(ui::Face::Ui, body_size, f.value, col_w - icon - t.size("space.2"));
                    const float h = note_lh + lh * static_cast<float>(std::max<std::size_t>(1, lines.size()));
                    if (draw && visible(top0, h)) {
                        c.icon(f.icon, ui::Rect{fx, top0 + (note_lh - icon) * 0.5f, icon, icon}, t.color("accent.gold"));
                        const float tx = fx + icon + t.size("space.2");
                        c.text(ui::Face::Ui, note_size, f.label, tx, c.centred_baseline(ui::Face::Ui, note_size, top0, note_lh), t.color("text.secondary"));
                        float vy = top0 + note_lh;
                        for (const std::string& l : lines) {
                            c.text(ui::Face::Ui, body_size, l, tx, c.centred_baseline(ui::Face::Ui, body_size, vy, lh), t.color(f.missing ? "text.disabled" : "text.primary"), true);
                            vy += lh;
                        }
                    }
                    lowest = std::max(lowest, top0 + h);
                }
                y = lowest + t.size("space.2");
            }
            y += gap;
            // The dataset's description, in an inset.
            if (description != nullptr) {
                const auto lines = c.wrap(ui::Face::Ui, body_size, description->value, area.w - 2 * gap);
                const float h = lh * static_cast<float>(lines.size()) + 2 * t.size("space.2");
                if (draw && visible(y, h)) {
                    c.fill(ui::Rect{area.x, y, area.w, h}, t.color("surface.sunken"), t.size("radius.control"));
                    float ly = y + t.size("space.2");
                    for (const std::string& l : lines) {
                        c.text(ui::Face::Ui, body_size, l, area.x + gap, c.centred_baseline(ui::Face::Ui, body_size, ly, lh), t.color("text.primary"));
                        ly += lh;
                    }
                }
                y += h + gap;
            }
            // Relations of the dataset and of the game, as emblems: a click opens the other state.
            int r = 0;
            for (const game::RelationSide side : {game::RelationSide::Bond, game::RelationSide::Hostile}) {
                heading(side == game::RelationSide::Bond ? "Alleanze e legami" : "Guerre e rivalità");
                std::vector<const game::RelationMark*> group;
                for (const game::RelationMark& m : marks)
                    if (m.side == side) group.push_back(&m);
                if (group.empty()) {
                    paragraph_at(area.x, area.w, "Nessuno registrato nello scenario.", ui::Face::Ui, note_size, "text.secondary");
                    y += gap;
                    continue;
                }
                const float e = 44, eg = t.size("space.2");
                float ex = area.x;
                for (const game::RelationMark* m : group) {
                    if (ex + e > area.x + area.w) {
                        ex = area.x;
                        y += e + eg;
                    }
                    if (draw && visible(y, e)) {
                        const std::string id = "card.relation." + std::to_string(r);
                        const ui::Rect box{ex, y, e, e};
                        const ui::Interaction in = c.interact(id, box, true, true);
                        const EmblemTexture* image = state_mark(m->tag, false);  // phase 2.12.1: or the provisional mark
                        if (image != nullptr && image->texture != 0 && (bench_skip_ & kSkipRelations) == 0) {
                            const ui::Rgba plate = symbol_plate(m->tag);  // phase 2.12.2: a light plate under dark lines
                            c.fill(box, plate.a > 0 ? plate : t.color("surface.sunken"));
                            const float aspect = image->height > 0 ? static_cast<float>(image->width) / static_cast<float>(image->height) : 1.0f;
                            const float iw = aspect >= 1 ? e - 4 : (e - 4) * aspect, ih = aspect >= 1 ? (e - 4) / aspect : e - 4;
                            c.image(image->texture, ui::Rect{ex + (e - iw) * 0.5f, y + (e - ih) * 0.5f, iw, ih});
                        } else if (const world::Nation* n = campaign_->nation(m->tag)) {
                            c.fill(box, ui::Rgba{n->color[0], n->color[1], n->color[2], 255});
                        }
                        c.frame(box, in.hovered ? 2.0f : 1.0f, t.color(side == game::RelationSide::Hostile ? "status.danger" : (in.hovered ? "text.gold" : "accent.gold")));
                        ui::focus_ring(c, id, box);
                        const world::Nation* n = campaign_->nation(m->tag);
                        ui::TooltipContent tip;
                        tip.title = n ? n->name : m->tag;
                        tip.text = capital_first(m->label);
                        tip.consequence = "Un clic apre il suo pannello.";
                        c.tooltip(id, std::move(tip));
                        if (in.triggered()) {
                            const std::string other = m->tag;
                            open_nation_panel(other, "Panoramica");
                        }
                    }
                    ++r;
                    ex += e + eg;
                }
                y += e + gap;
            }
            return y + offset - area.y;
        }
        // The tab's actions first (what the state played can do), then its sections.
        if (!actions.empty()) {
            heading("Azioni");
            float x = area.x;
            for (std::size_t k = 0; k < actions.size(); ++k) {
                const game::CardAction& a = actions[k];
                const float bw = std::min(area.w, c.text_width(ui::Face::UiBold, body_size, a.label) + button_pad * 2);
                if (x > area.x && x + bw > area.x + area.w) {
                    x = area.x;
                    y += button_h + t.size("space.2");
                }
                if (draw && visible(y, button_h)) {
                    ui::ButtonOptions o = ui::ButtonOptions::of(irreversible(a.id) ? ui::ButtonStyle::Danger : ui::ButtonStyle::Secondary);
                    o.enabled = a.enabled;
                    o.reason = a.reason;
                    if (irreversible(a.id)) o.consequence = "Chiede conferma: non si può annullare.";
                    if (ui::button(c, "card.action." + std::to_string(k), a.label, ui::Rect{x, y, bw, button_h}, o)) {
                        if (irreversible(a.id)) {
                            card_confirm_action_ = a.id;
                            card_confirm_label_ = a.label;
                        } else {
                            run_card_button(a.id);
                        }
                    }
                }
                x += bw + t.size("space.2");
            }
            y += button_h + gap;
        }
        int row_index = 0;
        for (const game::CardSection& sec : page->sections) {
            if (!sec.title.empty()) heading(sec.title);
            // ED-3.4: a strip of images (symbols, flags, variants, versions) on the parchment plate, with captions.
            if (!sec.images.empty()) {
                const float ih = sec.title == "Identità araldica" ? 104.0f : 64.0f, ig = t.size("space.3");
                const float cap_h = note_lh * 2;
                float ix = area.x;
                for (std::size_t k = 0; k < sec.images.size(); ++k) {
                    const game::CardImage& im = sec.images[k];
                    const float iw = std::max(ih * 0.6f, std::min(ih * 1.6f, ih * im.aspect));
                    // Wide enough for its caption and note: they never run into the next image.
                    const float cell = std::max({iw, 72.0f, c.text_width(ui::Face::UiBold, note_size, im.caption) + 8.0f,
                                                 im.note.empty() ? 0.0f : std::min(area.w, c.text_width(ui::Face::Ui, note_size, im.note) + 8.0f)});
                    if (ix > area.x && ix + cell > area.x + area.w) {
                        ix = area.x;
                        y += ih + cap_h + ig;
                    }
                    if (draw && visible(y, ih + cap_h)) {
                        const ui::Rect box{ix, y, std::max(iw, 72.0f), ih};  // the plate fits the image; the caption may be wider
                        c.fill(box, ui::Rgba{game::kSymbolPlate[0], game::kSymbolPlate[1], game::kSymbolPlate[2], 255});
                        const EmblemTexture* tex = emblem_texture(im.key, true);
                        if (tex != nullptr && tex->texture != 0) {
                            const float a = tex->height > 0 ? static_cast<float>(tex->width) / static_cast<float>(tex->height) : im.aspect;
                            float dw = ih - 6, dh = ih - 6;
                            if (a >= (box.w - 6) / (ih - 6)) dh = (box.w - 6) / a, dw = box.w - 6;
                            else dw = dh * a;
                            c.image(tex->texture, ui::Rect{ix + (box.w - dw) * 0.5f, y + (ih - dh) * 0.5f, dw, dh});
                        } else {
                            c.text(ui::Face::Ui, note_size, "immagine assente", ix + 4, c.centred_baseline(ui::Face::Ui, note_size, y, ih), t.color("status.warning"));
                        }
                        c.frame(box, 1, t.color("line.subtle"));
                        c.text(ui::Face::UiBold, note_size, im.caption, ix, c.centred_baseline(ui::Face::Ui, note_size, y + ih + 2, note_lh), t.color("text.primary"), true);
                        if (!im.note.empty())
                            c.text(ui::Face::Ui, note_size, im.note, ix, c.centred_baseline(ui::Face::Ui, note_size, y + ih + 2 + note_lh, note_lh), t.color("text.secondary"), true);
                    }
                    ix += cell + ig;
                }
                y += ih + cap_h + ig;
            }
            for (const game::CardChart& chart : card.charts) {
                if (chart.section != sec.title || chart.points.size() < 2) continue;
                if (draw && visible(y, chart_h)) {
                    const ui::Rect box{area.x, y, area.w, chart_h};
                    c.fill(box, t.color("surface.sunken"), t.size("radius.control"));
                    ui::ChartSeries series{{}, t.color("accent.gold")};
                    for (const auto& [day, value] : chart.points) series.values.push_back(static_cast<float>(value));
                    if ((bench_skip_ & kSkipCharts) == 0) ui::line_chart(c, ui::inset(box, ui::Insets::all(t.size("space.2"))), {series});
                }
                y += chart_h + t.size("space.2");
            }
            for (const game::CardRow& row : sec.rows) {
                if (row.label == "Descrizione") {  // the dataset's text: a paragraph, not a row
                    paragraph_at(area.x, area.w, row.value, ui::Face::Ui, body_size, "text.primary");
                    y += t.size("space.2");
                    continue;
                }
                const std::string id = "card.row." + std::to_string(row_index++);
                const std::string value = row.missing ? "non documentato" : row.value;
                const auto value_lines = c.wrap(ui::Face::Ui, body_size, value, area.w - label_w);
                const auto note_lines = row.note.empty() ? std::vector<std::string>{} : c.wrap(ui::Face::Ui, note_size, row.note, area.w - label_w);
                const float h = lh * static_cast<float>(std::max<std::size_t>(1, value_lines.size())) + note_lh * static_cast<float>(note_lines.size()) +
                                t.size("space.2");
                if (draw && visible(y, h)) {
                    const ui::Rect row_box{area.x, y, area.w, h};
                    const bool active = !row.tip.empty() || !row.select.empty();
                    if (active) {  // the row takes the hover; its label must not cover it
                        const ui::Interaction in = c.interact(id, row_box, true, !row.select.empty());
                        if (in.hovered) c.fill(row_box, t.color("surface.raised"), t.size("radius.control"));
                        ui::TooltipContent tip;
                        tip.title = row.label;
                        tip.text = row.tip;
                        if (!row.select.empty()) tip.consequence = "Un clic mostra i dettagli in questa scheda.";
                        c.tooltip(id, std::move(tip));
                        if (in.triggered() && !row.select.empty()) run_card_button("view:focus:" + row.select);
                        ui::focus_ring(c, id, row_box);
                    }
                    ui::label(c, ui::Rect{area.x, y, label_w - t.size("space.3"), lh}, row.label, label_style, active ? std::string{} : id + ".label");
                    float vy = y;
                    const ui::Rgba vc = t.color(row.missing ? "text.disabled" : (row.select.empty() ? "text.primary" : "text.gold"));
                    for (const std::string& line : value_lines) {
                        c.text(ui::Face::Ui, body_size, line, area.x + label_w, c.centred_baseline(ui::Face::Ui, body_size, vy, lh), vc, true);
                        vy += lh;
                    }
                    for (const std::string& line : note_lines) {
                        c.text(ui::Face::Ui, note_size, line, area.x + label_w, c.centred_baseline(ui::Face::Ui, note_size, vy, note_lh), t.color("text.secondary"));
                        vy += note_lh;
                    }
                }
                y += h;
            }
            y += gap;
        }
        return y + offset - area.y;
    };
    // Measured at the width of the view with its scroll bar: the drawing wraps at that width.
    panel_profile_.header += ms_from(t_page);  // the rest of the header: territory, caption, tabs
    const Uint64 t_measure = SDL_GetPerformanceCounter();
    const float content = lay(ui::Rect{body.x, body.y, ui::scroll_view_width(body.w), body.h}, 0.0f, false);
    panel_profile_.measure = ms_from(t_measure);
    const Uint64 t_draw = SDL_GetPerformanceCounter();
    const ui::Scroll scroll = ui::begin_scroll(c, "card.page", body, content);
    if ((bench_skip_ & kSkipPage) == 0) lay(scroll.view, scroll.offset, true);  // the benchmark's "header only"
    ui::end_scroll(c, scroll);
    panel_profile_.draw = ms_from(t_draw);

    // An irreversible action asks first: a modal over everything; Esc and «Annulla» cancel.
    if (!card_confirm_action_.empty()) {
        const ui::ConfirmResult answer = ui::confirm(c, "card.confirm", card_confirm_label_,
                                                     "Questa azione non si può annullare. " + std::string(card.title) + " la eseguirà subito.", "Conferma", "Annulla", true);
        if (answer == ui::ConfirmResult::Confirm) {
            const std::string id = card_confirm_action_;
            card_confirm_action_.clear();
            run_card_button(id);
        } else if (answer == ui::ConfirmResult::Cancel) {
            card_confirm_action_.clear();
        }
    }
}

}  // namespace aeternum::app

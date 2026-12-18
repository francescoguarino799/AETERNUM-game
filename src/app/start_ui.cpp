// Start screen (docs/start-screen.md): opened by "Nuova Partita". The real map
// of the chosen scenario fills the window; around it the scenarios and saves
// (left), the title and map controls (top), the selected nation (right), the
// recommended nations and the commands (bottom). The scenario shown is read
// from its file, never the game in progress; "Gioca" goes through
// start_campaign(), "Carica" through load_game(): no second start of a game.

#include "app/application.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

#include "game/politics.hpp"
#include "ui/components.hpp"
#include "ui/layout.hpp"

namespace aeternum::app {

// Phase 2.14: the old fixed colours are gone; every colour comes from the tokens of the theme (src/ui).


// --- opening and closing ---------------------------------------------------------------------

void Application::open_start_screen(int scenario) {
    geo::IssueLog log;
    scenarios_ = game::list_scenarios(options_.root, log);
    if (!start_rules_) {
        geo::IssueLog rlog;
        start_rules_ = game::load_start_screen_rules(options_.root / "data/rules/start_screen.json", rlog);
        if (!start_rules_) start_rules_ = game::StartScreenRules{};  // the documented defaults
    }
    refresh_saves();  // phase 2.13: the same scan (and cache) as the Load page
    shell_.enter(Scene::Start);
    start_tab_ = 1;
    start_save_ = -1;
    start_notice_.clear();
    start_filter_ = {};
    start_search_focus_ = false;
    dragging_ = false;
    int index = 0;
    for (std::size_t i = 0; i < scenarios_.size(); ++i)
        if (scenarios_[i].id == options_.campaign) index = static_cast<int>(i);
    if (scenario >= 0 && scenario < static_cast<int>(scenarios_.size())) index = scenario;  // phase 2.13: chosen on the Scenarios page
    // Phase 4.6: -2 = the scenario chosen in the catalog (scenario_selection_); otherwise no choice is carried.
    if (scenario == -2) {
        for (std::size_t i = 0; i < scenarios_.size(); ++i)
            if (scenarios_[i].id == scenario_selection_.id) index = static_cast<int>(i);
    } else {
        scenario_selection_ = {};
    }
    if (scenario == -1) start_from_scenarios_ = false;
    start_select_scenario(index);
    std::cout << "start screen opened: " << start_catalog_.entries().size() << " nations, " << start_catalog_.playable_count() << " playable" << std::endl;
}

void Application::close_start_screen() {
    SDL_StopTextInput(window_);
    // The map goes back to the campaign of the game (or of the menu): nothing of it was touched.
    start_preview_.reset();
    country_selection_.clear();  // phase 4.7: a choice is never carried past the screen
    campaign_ = sim_ ? &sim_->state().campaign : nullptr;
    label_blockers_.clear();
    state_ = {};
    has_selection_ = false;
    apply_mode(render::MapMode::Political);
    open_menu();
    // Phase 2.13: opened from the Scenarios page, "Indietro" goes back to it (the scenario still chosen).
    if (start_from_scenarios_) {
        const std::string chosen = scenario_selection_.id;
        open_scenarios(true);
        if (!chosen.empty()) catalog_select(chosen);  // the same card open again
        start_from_scenarios_ = false;
    }
}

void Application::start_select_scenario(int index) {
    if (scenarios_.empty()) {
        start_notice_ = "Nessuno scenario in data/campaigns.";
        return;
    }
    scenario_index_ = std::clamp(index, 0, static_cast<int>(scenarios_.size()) - 1);
    const std::string& id = scenarios_[static_cast<std::size_t>(scenario_index_)].id;
    // Phase 4.7: the scenario through the loader and the validator of phase 4.5 (no second reading of the files): the
    // manifest, the modules and the references. One that does not load is never shown as choosable.
    world::ScenarioReport report;
    auto scenario = world::load_scenario(options_.root, id, report);
    if (scenario) {
        const std::vector<std::string> units = sim::unit_type_ids(engine_);
        world::validate_scenario(*scenario, *world_, report, units.empty() ? nullptr : &units);
    }
    if (!scenario || report.blocked()) {
        start_notice_ = "Scenario non caricabile: " + id + (report.first_error() ? " (" + report.first_error()->message + ")" : std::string());
        return;  // the scenario shown before stays as it was
    }
    // The map shows the scenario as its files describe it; the game in progress is not touched.
    start_preview_ = std::move(*scenario);
    campaign_ = &start_preview_->world;
    state_ = {};
    has_selection_ = false;
    chosen_tag_.clear();
    country_selection_.clear();
    // The data the choice refers to: the catalog's, when it chose this scenario, otherwise the ones just read.
    if (scenario_selection_.id == id) country_selection_.scenario = scenario_selection_;
    else country_selection_.scenario = {id, start_preview_->manifest.start_date, start_preview_->content_sha256, start_preview_->manifest.data_version};
    apply_mode(render::MapMode::Political);
    start_catalog_ = game::NationCatalog::build(*campaign_);
    start_territory_ = game::TerritoryIndex::build(*campaign_, *world_);
    start_recommended_ = game::recommended_nations(start_catalog_, heraldry_ ? &*heraldry_ : nullptr, *start_rules_);
    start_refilter();
    start_fit_view();
}

void Application::start_fit_view() {
    camera_->fit_world();
    camera_->set_center(geo::Vec2{10.0, 25.0});
    if (!campaign_ || !start_territory_.regional()) return;
    // A regional scenario: its provinces framed in the part of the map no panel covers.
    std::vector<geo::Vec2> points;
    for (const world::ProvinceRecord& p : world_->provinces)
        if (campaign_->state(p.id)) points.push_back(projection_->forward(p.label_point));
    const StartLayout l = start_layout();
    // Below the band that says the scenario is regional (about 40 units under the top bar).
    const game::ScreenRect free{l.left.x1 * l.s, (l.top.y1 + 48.0f) * l.s, l.right.x0 * l.s, l.bottom.y0 * l.s};
    if (const auto fit = game::fit_view(points, camera_->viewport_width(), camera_->viewport_height(), free, camera_->min_pixels_per_unit(), 60.0 * pixel_scale_)) {
        camera_->set_pixels_per_unit(fit->pixels_per_unit);
        camera_->set_center(geo::Vec2{fit->center_x, fit->center_y});
    }
}

void Application::start_refilter() {
    start_rows_ = start_catalog_.filter(start_filter_);
    start_scroll_ = 0;
}

// A nation chosen in the list, on the map or among the recommended: its card,
// its territory outlined; the camera moves only when asked (list and shortcuts).
void Application::start_select_nation(const std::string& tag, bool centre) {
    const world::Nation* n = campaign_ ? campaign_->nation(tag) : nullptr;
    if (!n || !country_selection_.highlight(start_catalog_, tag)) return;  // only a state of the scenario
    chosen_tag_ = tag;
    start_save_ = -1;
    start_notice_.clear();  // an earlier refusal was about another choice
    start_pulse_at_ = std::chrono::steady_clock::now();
    // The province the card follows: the capital, otherwise the first held (phase 4.7: from the index, no scan).
    std::optional<std::uint32_t> province;
    if (const game::Territory* t = start_territory_.of(tag); t && !t->provinces.empty()) province = t->capital ? *t->capital : t->provinces.front();
    state_ = {};
    state_.owner = tag;
    state_.province = province;
    state_.open = true;
    has_selection_ = false;
    update_state_highlight();
    if (centre && province) {
        // Zoom first, then centre: the zoom keeps the screen centre where it is.
        camera_->set_pixels_per_unit(std::max(camera_->pixels_per_unit(), 14.0 * pixel_scale_));
        camera_->set_center(projection_->forward(world_->provinces[*province].label_point));
    }
}

bool Application::start_play() {
    if (start_save_ >= 0 && start_save_ < static_cast<int>(saves_.size())) {
        const sim::SaveInfo& s = saves_[static_cast<std::size_t>(start_save_)];
        if (!s.loadable) {
            start_notice_ = "Salvataggio non caricabile: " + s.problem;
            return false;
        }
        std::string error;
        if (!load_game(s.path, error)) {  // the save system of the menu, as "Carica Partita"
            start_notice_ = "Caricamento non riuscito: " + error;
            return false;
        }
        // campaign_ now points into the loaded game: the preview can go.
        SDL_StopTextInput(window_);
        start_preview_.reset();
        label_blockers_.clear();
        return true;
    }
    // Phase 4.7: "Gioca" is the confirmation: the highlighted state becomes the confirmed one, never on a click alone.
    if (const game::StartCheck ok = country_selection_.confirm(start_catalog_); !ok.ok) {
        start_notice_ = ok.reason;
        return false;
    }
    // The one start of a campaign: the scenario read again, checked against the choice, built with its player.
    const std::string tag = country_selection_.confirmed;
    if (!start_campaign(&country_selection_)) {
        const std::string why = menu_notice_.empty() ? std::string("Avvio non riuscito") : menu_notice_;
        // Back to a coherent screen: the scenario as its files say now, the same state highlighted (not confirmed), the
        // reason shown. The game in progress was not touched.
        shell_.enter(Scene::Start);
        start_select_scenario(scenario_index_);
        start_select_nation(tag, false);
        start_notice_ = why;
        std::cout << "start refused: " << why << std::endl;
        return false;
    }
    // campaign_ now points into the new game: the preview can go.
    SDL_StopTextInput(window_);
    start_preview_.reset();
    label_blockers_.clear();
    return true;
}

// --- layout ----------------------------------------------------------------------------------
// Phase 2.14: in logical units of the interface (window pixels divided by the interface scale), like the menu and the
// pages: the same boxes at every size and scale. `s` is kept for the map's label blockers (pixels).

Application::StartLayout Application::start_layout() const {
    const float scale = ui_ ? ui_->scale() : 1.0f;
    const float w = static_cast<float>(camera_->viewport_width()) / scale, h = static_cast<float>(camera_->viewport_height()) / scale;
    StartLayout l;
    l.s = scale;
    const float m = 16.0f, bottom_h = std::clamp(h * 0.17f, 132.0f, 156.0f);
    l.top = {0, 0, w, 52.0f};
    l.left = {m, l.top.y1 + m, m + std::clamp(w * 0.27f, 300.0f, 400.0f), h - m};
    l.right = {w - m - std::clamp(w * 0.28f, 300.0f, 430.0f), l.top.y1 + m, w - m, h - bottom_h - 2 * m};
    l.bottom = {l.left.x1 + m, h - bottom_h - m, w - m, h - m};
    return l;
}

namespace {
ui::Rect box_of(const game::ScreenBox& b) { return ui::Rect{b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0}; }
}  // namespace

// --- drawing ---------------------------------------------------------------------------------

void Application::draw_start() {
    // 1. The map of the scenario, with the political colours and its own labels (native: the map's renderer).
    const StartLayout l = start_layout();
    const float px = l.s;  // logical units -> pixels
    const auto to_px = [px](const game::ScreenBox& b) { return game::ScreenBox{b.x0 * px, b.y0 * px, b.x1 * px, b.y1 * px}; };
    label_blockers_ = {to_px(l.top), to_px(l.left), to_px(l.right), to_px(l.bottom)};
    render::FrameOptions options;
    options.mode = mode_;
    options.detail = map::choose_detail(camera_->pixels_per_unit() / pixel_scale_);
    options.show_rivers = show_rivers_;
    // Phase 4.7: the highlighted state washed lightly, its boundary widened for a moment after the choice.
    options.territory_wash = true;
    const double since = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_pulse_at_).count();
    options.territory_pulse = since < 0.6 ? static_cast<float>(1.0 - since / 0.6) : 0.0f;
    if (start_hover_.kind != game::PickKind::None && start_hover_.kind != game::PickKind::Sea && start_hover_.kind != game::PickKind::SeaZone)
        options.hover = render::Selection{start_hover_.layer, start_hover_.feature};
    renderer_->render(*camera_, options);
    const int w = camera_->viewport_width(), h = camera_->viewport_height();
    renderer_->begin_overlay(w, h);
    emblem_loads_left_ = 4;
    draw_map_labels();
    if (mode_ == render::MapMode::Political) draw_capitals();
    renderer_->flush_overlay();
    menu_hits_.clear();
    // 2. Everything else with the interface components (phase 2.14): the language of the menu and of the pages.
    if (ui_) {
        ui_begin_frame();
        draw_start_ui();
        ui_end_frame();
    }
    renderer_->end_overlay();
    // What changes the scene or the scenario runs after the frame, as it did from the events before phase 2.14.
    if (start_deferred_) {
        auto action = std::move(start_deferred_);
        start_deferred_ = nullptr;
        action();
    }
}

void Application::draw_start_ui() {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const StartLayout l = start_layout();
    const ui::TextStyle body = ui::text_style(c, ui::Face::Ui, "font.md", "text.primary");
    const ui::TextStyle secondary = ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary");
    const ui::TextStyle warning = ui::text_style(c, ui::Face::Ui, "font.sm", "status.warning");
    const float lh_md = c.line_height(ui::Face::Ui, t.size("font.md")), lh_sm = c.line_height(ui::Face::Ui, t.size("font.sm"));
    const auto emblem = [&](const std::string& tag, const ui::Rect& r, bool urgent) {
        // The state's symbol, or its provisional mark (phase 2.12.1), on its plate (2.12.2); nothing while it decodes.
        if (const EmblemTexture* mark = state_mark(tag, urgent); mark != nullptr && mark->texture != 0) {
            const heraldry::Fit f = heraldry::fit_image(mark->width, mark->height, r.w, r.h);
            const ui::Rect er{r.x + (r.w - f.width) * 0.5f, r.y + (r.h - f.height) * 0.5f, f.width, f.height};
            if (const ui::Rgba plate = symbol_plate(tag); plate.a > 0) c.fill(er, plate);
            c.image(mark->texture, er);
        }
    };

    // 2a. Top bar: what the mouse does, the scenario's title, the map's controls.
    c.set_layer(ui::Layer::Hud);
    const ui::Rect top = box_of(l.top);
    c.block("start.top", top);
    c.fill(top, t.color("surface.primary", 0.96f));
    c.fill(ui::Rect{top.x, top.y + top.h - 1.0f, top.w, 1.0f}, t.color("accent.gold", 0.7f));
    const game::ScenarioInfo* sc = scenarios_.empty() ? nullptr : &scenarios_[static_cast<std::size_t>(scenario_index_)];
    std::string title = sc ? sc->name : "Nessuno scenario";
    if (sc && start_rules_)
        if (const auto it = start_rules_->titles.find(sc->id); it != start_rules_->titles.end()) title = it->second;
    const float tsize = t.size("font.xl");
    float controls_x = top.x + top.w;  // where the map's controls begin (set below)
    {
        struct Control {
            const char* id;
            const char* label;
            bool on;
            std::function<void()> act;
            const char* what;
        };
        const std::vector<Control> controls = {
            {"start.map.reset", "Vista iniziale", false, [this] { start_fit_view(); }, "Rimette la vista iniziale dello scenario (tasto H)."},
            {"start.map.emblems", "Stemmi", show_emblems_, [this] { show_emblems_ = !show_emblems_; }, "Mostra o nasconde gli stemmi sulla mappa."},
            {"start.map.names", "Nomi", options_.state_labels, [this] { options_.state_labels = !options_.state_labels; }, "Mostra o nasconde i nomi degli Stati."},
            {"start.map.physical", "Fisica", mode_ == render::MapMode::Physical, [this] { apply_mode(render::MapMode::Physical); update_state_highlight(); }, "La mappa fisica."},
            {"start.map.political", "Politica", mode_ == render::MapMode::Political, [this] { apply_mode(render::MapMode::Political); update_state_highlight(); }, "La mappa politica dello scenario."},
        };
        // Drawn from left to right, as they read: the Tab order follows the eye (phase 2.14).
        const float ch = t.size("control.compact");
        float total = 0;
        for (const Control& k : controls) total += c.text_width(ui::Face::UiBold, t.size("font.sm"), k.label) + t.size("space.3") * 2 + 4.0f + 6.0f;
        float bx = top.x + top.w - 16.0f - total + 6.0f;
        controls_x = bx;
        for (auto it = controls.rbegin(); it != controls.rend(); ++it) {
            const Control& k = *it;
            const float bw = c.text_width(ui::Face::UiBold, t.size("font.sm"), k.label) + t.size("space.3") * 2 + 4.0f;
            ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
            o.selected = k.on;  // the switches that are on read as chosen (gold), not by colour alone: the label says it too
            o.description = k.what;
            if (ui::button(c, k.id, k.label, ui::Rect{bx, top.y + (top.h - ch) * 0.5f, bw, ch}, o)) k.act();
            bx += bw + 6.0f;
        }
    }
    // Phase 2.14: the title centred when it fits between the help and the controls; otherwise at the left, without the
    // help, cut with «…» if even that is too narrow (1280x720 at 150%: 853 units). Nothing overlaps.
    {
        const std::string help = "Trascina: sposta · Rotella: zoom · Clic: scegli lo Stato";
        const float title_w = c.text_width(ui::Face::HistoricCaps, tsize, title);
        const float help_w = c.text_width(ui::Face::Ui, t.size("font.sm"), help);
        const float centred_x = top.x + (top.w - title_w) * 0.5f;
        const float base = c.centred_baseline(ui::Face::HistoricCaps, tsize, top.y, top.h);
        if (centred_x > top.x + 16.0f + help_w + 16.0f && centred_x + title_w < controls_x - 16.0f) {
            ui::label(c, ui::Rect{top.x + 16.0f, top.y, help_w + 4.0f, top.h}, help, secondary);
            c.text(ui::Face::HistoricCaps, tsize, title, centred_x, base, t.color("text.gold"));
        } else {
            const float room = std::max(0.0f, controls_x - 16.0f - (top.x + 16.0f));
            c.text(ui::Face::HistoricCaps, tsize, c.ellipsize(ui::Face::HistoricCaps, tsize, title, room), top.x + 16.0f, base, t.color("text.gold"));
        }
    }

    // Phase 4.7: a regional scenario says so over the map: the grey provinces are not part of it, and cannot be chosen.
    if (start_territory_.regional() && start_preview_) {
        const std::string region = start_preview_->manifest.region.empty() ? std::string() : start_preview_->manifest.region + ": ";
        std::string scope = "Scenario regionale. " + region + std::to_string(start_territory_.defined()) +
                            " province descritte; le aree grigie non fanno parte dello scenario e non si possono scegliere.";
        const float x0 = l.left.x1 + 16.0f, x1 = l.right.x0 - 16.0f;
        // Narrow windows: the short form, never the long one cut (the grey areas must be explained whole).
        if (c.text_width(ui::Face::Ui, t.size("font.sm"), scope) + 32.0f > x1 - x0)
            scope = "Scenario regionale: " + std::to_string(start_territory_.defined()) + " province. Aree grigie: fuori dallo scenario.";
        const float sw = std::min(x1 - x0, c.text_width(ui::Face::Ui, t.size("font.sm"), scope) + 32.0f);
        if (sw > 120.0f) {
            const ui::Rect band{x0 + (x1 - x0 - sw) * 0.5f, l.top.y1 + 10.0f, sw, lh_sm + 12.0f};
            c.block("start.scope", band);
            c.fill(band, t.color("surface.primary", 0.9f), t.size("radius.control"));
            c.fill(ui::Rect{band.x, band.y + band.h - 1.0f, band.w, 1.0f}, t.color("accent.gold", 0.6f));
            ui::label(c, ui::inset(band, ui::Insets{16.0f, 6.0f, 16.0f, 6.0f}), c.ellipsize(ui::Face::Ui, t.size("font.sm"), scope, band.w - 32.0f), secondary, "start.scope.text");
        }
    }

    // 2b. Left panel: scenarios, nations, saves.
    const ui::Rect left_inner = ui::panel(c, "start.left", box_of(l.left));
    ui::Rect left = left_inner;
    {
        const ui::TabBarResult tabs = ui::tab_bar(c, "start.tabs", std::vector<std::string>{"Scenari", "Nazioni", "Salvataggi"}, start_tab_,
                                                  ui::take_top(left, t.size("control.standard"), t.size("space.3")), "Altre");
        if (tabs.clicked >= 0 && tabs.clicked != start_tab_) {
            start_tab_ = tabs.clicked;
            start_scroll_ = 0;
            if (start_tab_ == 2) refresh_saves();
        }
    }
    if (start_tab_ == 0) {
        const float row_h = 62.0f;
        const ui::Rect list = ui::take_top(left, std::min(row_h * static_cast<float>(scenarios_.size()), row_h * 3.0f), t.size("space.3"));
        ui::list(c, "start.scenarios", list, static_cast<int>(scenarios_.size()), row_h, [&](int i, const ui::Rect& row) {
            const game::ScenarioInfo& s = scenarios_[static_cast<std::size_t>(i)];
            const std::string id = "start.scenario." + std::to_string(i);
            const ui::Rect box{row.x, row.y + 1.0f, row.w, row.h - 2.0f};
            const ui::Interaction in = c.interact(id, box, s.available);
            const bool on = i == scenario_index_;
            if (on || in.hovered) c.fill(box, t.color(on ? "surface.secondary" : "button.secondary.hover"), t.size("radius.control"));
            if (on) c.fill(ui::Rect{box.x, box.y + 6.0f, 3.0f, box.h - 12.0f}, t.color("accent.gold"));
            const ui::Rect inner = ui::inset(box, ui::Insets{t.size("space.4"), t.size("space.2"), t.size("space.3"), t.size("space.2")});
            const float lt = c.line_height(ui::Face::Historic, t.size("font.lg"), "title");
            ui::label(c, ui::Rect{inner.x, inner.y, inner.w, lt}, s.name,
                      ui::TextStyle{ui::Face::Historic, t.size("font.lg"), t.color(on ? "text.gold" : "text.primary"), ui::Align::Start, true});
            ui::label(c, ui::Rect{inner.x, inner.y + lt, inner.w, lh_sm}, s.start_date + " · " + std::to_string(s.nations) + " Stati · " + game::scenario_status_label(s.status),
                      ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary", ui::Align::Start, true));
            ui::focus_ring(c, id, box);
            if (in.triggered() && i != scenario_index_) {
                c.cue("ui.select");
                start_deferred_ = [this, i] { start_select_scenario(i); };
            }
        });
        if (start_preview_) {
            const std::string note = start_preview_->world.description.empty() ? "Nessuna descrizione nel file dello scenario." : start_preview_->world.description;
            const std::string counts = std::to_string(start_catalog_.entries().size()) + " nazioni: " + std::to_string(start_catalog_.playable_count()) + " avviabili, " +
                                       std::to_string(start_catalog_.entries().size() - start_catalog_.playable_count()) + " senza territorio.";
            const float content = lh_md + ui::paragraph_height(c, ui::scroll_view_width(left.w), note, secondary) + t.size("space.3") + lh_md * 2;
            const ui::Scroll sc2 = ui::begin_scroll(c, "start.scenario.note", left, content);
            float y = sc2.view.y - sc2.offset;
            ui::label(c, ui::Rect{sc2.view.x, y, sc2.view.w, lh_md}, "Nota sui dati dello scenario", ui::text_style(c, ui::Face::UiBold, "font.md", "text.gold"));
            y += lh_md;
            y += ui::paragraph(c, ui::Rect{sc2.view.x, y, sc2.view.w, sc2.view.h}, note, secondary) + t.size("space.3");
            (void)ui::paragraph(c, ui::Rect{sc2.view.x, y, sc2.view.w, sc2.view.h}, counts, body);
            ui::end_scroll(c, sc2);
        }
    } else if (start_tab_ == 1) {
        // Search: a text field (phase 2.14: caret, selection, clipboard); the list follows every letter.
        ui::TextFieldOptions so;
        so.placeholder = "Cerca per nome, sigla o capitale…";
        const ui::TextFieldResult typed = ui::text_field(c, "start.search", ui::take_top(left, t.size("control.standard"), t.size("space.3")), start_filter_.query, so);
        if (typed.changed) start_refilter();
        if (typed.submitted && !start_rows_.empty()) start_select_nation(start_catalog_.entries()[start_rows_.front()].tag, true);
        // Filters: the values of the data only.
        const std::vector<std::string> regions = start_catalog_.regions();
        std::vector<std::string> region_values{"Tutte le regioni"};
        for (const std::string& r : regions) region_values.push_back(game::region_label(r));
        int region = 0;
        for (std::size_t i = 0; i < regions.size(); ++i)
            if (regions[i] == start_filter_.region) region = static_cast<int>(i) + 1;
        // One filter per row: their values are read whole (no label cut).
        const ui::Rect region_box = ui::take_top(left, t.size("control.compact"), t.size("space.2"));
        const ui::Rect filters = ui::take_top(left, t.size("control.compact"), t.size("space.3"));
        if (ui::choice(c, "start.region", region_box, region_values, region)) {
            start_filter_.region = region == 0 ? std::string() : regions[static_cast<std::size_t>(region - 1)];
            start_refilter();
        }
        using T = game::StartFilter::Territory;
        int land = start_filter_.territory == T::Any ? 0 : start_filter_.territory == T::WithTerritory ? 1 : 2;
        if (ui::choice(c, "start.territory", filters, {"Tutti gli Stati", "Solo avviabili", "Senza territorio (non avviabili)"}, land)) {
            start_filter_.territory = land == 0 ? T::Any : land == 1 ? T::WithTerritory : T::WithoutTerritory;
            start_refilter();
        }
        // Phase 4.7: the order of the list, by name or by territory (most provinces first).
        int order = start_filter_.sort == game::StartFilter::Sort::Territory ? 1 : 0;
        if (ui::choice(c, "start.sort", ui::take_top(left, t.size("control.compact"), t.size("space.3")), {"Per nome", "Per territorio"}, order)) {
            start_filter_.sort = order == 1 ? game::StartFilter::Sort::Territory : game::StartFilter::Sort::Name;
            start_refilter();
        }
        ui::label(c, ui::take_top(left, lh_sm, t.size("space.2")),
                  std::to_string(start_rows_.size()) + " di " + std::to_string(start_catalog_.entries().size()) + " nazioni", secondary, "start.count");
        if (start_rows_.empty()) {
            (void)ui::paragraph(c, left, "Nessuna nazione corrisponde alla ricerca.", body);
        } else {
            const float row_h = 50.0f;
            ui::list(c, "start.nations", left, static_cast<int>(start_rows_.size()), row_h, [&](int i, const ui::Rect& row) {
                const game::NationEntry& e = start_catalog_.entries()[start_rows_[static_cast<std::size_t>(i)]];
                const std::string id = "start.nation." + e.tag;
                const ui::Rect box{row.x, row.y + 1.0f, row.w, row.h - 2.0f};
                const ui::Interaction in = c.interact(id, box);
                const bool on = e.tag == chosen_tag_;
                if (on || in.hovered) c.fill(box, t.color(on ? "surface.secondary" : "button.secondary.hover"), t.size("radius.control"));
                if (on) c.fill(ui::Rect{box.x, box.y + 6.0f, 3.0f, box.h - 12.0f}, t.color("accent.gold"));
                emblem(e.tag, ui::Rect{box.x + 8.0f, box.y + 6.0f, box.h - 12.0f, box.h - 12.0f}, false);
                const float x = box.x + box.h + 4.0f;
                ui::label(c, ui::Rect{x, box.y + 4.0f, box.x + box.w - x - 8.0f, lh_md}, e.name,
                          ui::text_style(c, ui::Face::UiBold, "font.md", on ? "text.gold" : e.playable ? "text.primary" : "text.secondary", ui::Align::Start, true));
                const std::string sub = e.playable ? (e.capital.empty() ? "capitale non documentata" : e.capital) + " · " + std::to_string(e.provinces) + " province"
                                                   : "senza territorio: non avviabile";
                ui::label(c, ui::Rect{x, box.y + 4.0f + lh_md, box.x + box.w - x - 8.0f, lh_sm}, sub,
                          ui::text_style(c, ui::Face::Ui, "font.sm", e.playable ? "text.secondary" : "status.warning", ui::Align::Start, true));
                ui::focus_ring(c, id, box);
                if (!e.playable) {
                    ui::TooltipContent tip;
                    tip.title = e.name;
                    tip.reason = e.blocked_reason;
                    c.tooltip(id, std::move(tip));
                }
                if (in.triggered()) {
                    c.cue("ui.select");
                    start_select_nation(e.tag, true);
                }
            });
        }
    } else {
        if (saves_.empty()) {
            (void)ui::paragraph(c, left, "Nessuna partita salvata in " + game::utf8_path(saves_dir_) + ". Durante una partita: «Salva» nel menu di pausa, F5 per il salvataggio rapido.", body);
        } else {
            const float row_h = 72.0f;
            ui::list(c, "start.saves", left, static_cast<int>(saves_.size()), row_h, [&](int i, const ui::Rect& row) {
                const sim::SaveInfo& sv = saves_[static_cast<std::size_t>(i)];
                const std::string id = "start.save." + std::to_string(i);
                const ui::Rect box{row.x, row.y + 1.0f, row.w, row.h - 2.0f};
                const ui::Interaction in = c.interact(id, box);
                const bool on = i == start_save_;
                if (on || in.hovered) c.fill(box, t.color(on ? "surface.secondary" : "button.secondary.hover"), t.size("radius.control"));
                if (on) c.fill(ui::Rect{box.x, box.y + 6.0f, 3.0f, box.h - 12.0f}, t.color("accent.gold"));
                const ui::Rect inner = ui::inset(box, ui::Insets{t.size("space.4"), t.size("space.2"), t.size("space.3"), t.size("space.2")});
                ui::label(c, ui::Rect{inner.x, inner.y, inner.w, lh_md}, game::save_title(sv),
                          ui::text_style(c, ui::Face::UiBold, "font.md", sv.loadable ? "text.primary" : "status.danger", ui::Align::Start, true));
                const std::string who = sv.meta.player_name.empty() ? (sv.meta.player.empty() ? std::string("osservatore") : sv.meta.player) : sv.meta.player_name;
                ui::label(c, ui::Rect{inner.x, inner.y + lh_md, inner.w, lh_sm}, sv.loadable ? who + " · " + sv.meta.game_date + " · " + sv.meta.scenario : sv.problem,
                          ui::text_style(c, ui::Face::Ui, "font.sm", sv.loadable ? "text.secondary" : "status.danger", ui::Align::Start, true));
                ui::focus_ring(c, id, box);
                if (in.triggered()) {
                    c.cue("ui.select");
                    start_save_ = i;
                }
            });
        }
    }

    // 2c. Right panel: the nation chosen, or the save chosen, from the data only.
    const ui::Rect right_inner = ui::panel(c, "start.right", box_of(l.right));
    const world::Nation* n = campaign_ ? campaign_->nation(chosen_tag_) : nullptr;
    const game::NationEntry* entry = start_catalog_.find(chosen_tag_);
    // Phase 4.7: rows of the card; a header starts a block, a missing value is shown quieter.
    struct Row {
        std::string k, v;
        bool header = false, missing = false;
    };
    std::vector<Row> facts;
    std::string heading, kind_line, caption_line, warn_line;
    bool caption_missing = false;
    if (start_save_ >= 0 && start_save_ < static_cast<int>(saves_.size())) {
        const sim::SaveInfo& sv = saves_[static_cast<std::size_t>(start_save_)];
        heading = "Partita salvata";
        facts = {{"Nome", game::save_title(sv)},
                 {"Stato", sv.meta.player_name.empty() ? sv.meta.player : sv.meta.player_name},
                 {"Data della campagna", sv.meta.game_date},
                 {"Scenario", sv.meta.scenario},
                 {"Salvata il", game::local_time_label(sv.meta.saved_at)},
                 {"Tipo", sv.loadable ? game::save_kind_label(game::save_kind(sv.meta)) : "non caricabile"}};
        if (!sv.loadable) warn_line = "Non caricabile: " + sv.problem + ".";
    } else if (n && entry) {
        const auto sym = state_symbols_.find(n->tag);
        const game::CardSymbol symbol = sym != state_symbols_.end() ? sym->second : game::CardSymbol{};
        heading = n->name;
        kind_line = game::entity_type_label(n->entity_type);
        caption_line = symbol.present ? symbol.caption + " · " + symbol.status : "Simbolo non documentato · segnaposto provvisorio";
        caption_missing = !symbol.present;
        // Phase 4.7: the card from the scenario's data only (game::nation_card), block by block.
        if (start_preview_)
            for (const game::CardBlock& block : game::nation_card(*start_preview_, *world_, start_territory_, *entry)) {
                facts.push_back({block.title, "", true, false});
                for (const game::CardFact& f : block.facts) facts.push_back({f.label, f.value, false, f.missing});
            }
        const std::string certainty = n->confidence == "high" ? "alta" : n->confidence == "medium" ? "media" : n->confidence == "low" ? "bassa" : n->confidence;
        facts.push_back({"Fonti", "", true, false});
        facts.push_back({"Dati", (n->status == "draft" ? std::string("bozza") : n->status) + (certainty.empty() ? "" : ", certezza " + certainty)});
        if (!n->notes.empty()) facts.push_back({"Nota del dataset", n->notes});
        if (!entry->playable) warn_line = "Non avviabile: " + entry->blocked_reason + ".";
    }
    if (heading.empty()) {
        (void)ui::paragraph(c, right_inner, "Scegli uno Stato cliccando sulla mappa, nell'elenco «Nazioni» o tra i consigliati qui sotto.", body);
    } else {
        const float key_w = std::min(150.0f, right_inner.w * 0.38f), val_w = ui::scroll_view_width(right_inner.w) - key_w - t.size("space.3");
        // Phase 2.14: the head of a nation as tall as its name, type, colour and caption wrapped at this width.
        const float head_w = ui::scroll_view_width(right_inner.w) - 118.0f;
        const ui::TextStyle head_name{ui::Face::Historic, t.size("font.xl"), t.color("text.gold"), ui::Align::Start, false};
        const float head_h = n && entry && start_save_ < 0
                                 ? std::max(110.0f, ui::paragraph_height(c, head_w, heading, head_name) + lh_md + lh_sm +
                                                        ui::paragraph_height(c, head_w, caption_line, caption_missing ? warning : secondary) + t.size("space.2"))
                                 : c.line_height(ui::Face::Historic, t.size("font.xl"), "title") + t.size("space.3");
        float content = head_h + t.size("space.3");
        for (const Row& r : facts) content += r.header ? lh_md + t.size("space.3") : std::max(lh_md, ui::paragraph_height(c, val_w, r.v, r.missing ? secondary : body)) + t.size("space.2");
        if (!warn_line.empty()) content += ui::paragraph_height(c, ui::scroll_view_width(right_inner.w), warn_line, warning) + t.size("space.3");
        const ui::Scroll card = ui::begin_scroll(c, "start.card", right_inner, content);
        float y = card.view.y - card.offset;
        if (n && entry && start_save_ < 0) {
            emblem(n->tag, ui::Rect{card.view.x, y, 104.0f, 104.0f}, true);
            const float hx = card.view.x + 118.0f, hw = card.view.w - 118.0f;
            float hy = y;
            const ui::TextStyle name_style{ui::Face::Historic, t.size("font.xl"), t.color("text.gold"), ui::Align::Start, false};
            hy += ui::paragraph(c, ui::Rect{hx, hy, hw, 80.0f}, heading, name_style);
            ui::label(c, ui::Rect{hx, hy, hw, lh_md}, kind_line, body);
            hy += lh_md;
            c.fill(ui::Rect{hx, hy + 4.0f, 28.0f, 10.0f}, ui::Rgba{n->color[0], n->color[1], n->color[2], 255});
            ui::label(c, ui::Rect{hx + 36.0f, hy, hw - 36.0f, lh_sm}, "colore politico", secondary);
            hy += lh_sm;
            (void)ui::paragraph(c, ui::Rect{hx, hy, hw, head_h}, caption_line, caption_missing ? warning : secondary);
            y += head_h;
        } else {
            ui::label(c, ui::Rect{card.view.x, y, card.view.w, head_h}, heading,
                      ui::TextStyle{ui::Face::Historic, t.size("font.xl"), t.color("text.gold"), ui::Align::Start, true});
            y += head_h;
        }
        c.fill(ui::Rect{card.view.x, y, card.view.w, 1.0f}, t.color("line.subtle"));
        y += t.size("space.3");
        for (const Row& r : facts) {
            if (r.header) {  // a block: its title in gold small capitals, a hairline under it
                y += t.size("space.1");
                ui::label(c, ui::Rect{card.view.x, y, card.view.w, lh_md}, r.k, ui::text_style(c, ui::Face::UiBold, "font.sm", "text.gold"));
                c.fill(ui::Rect{card.view.x, y + lh_md - 1.0f, card.view.w, 1.0f}, t.color("line.subtle"));
                y += lh_md + t.size("space.2");
                continue;
            }
            const float hgt = std::max(lh_md, ui::paragraph_height(c, val_w, r.v, r.missing ? secondary : body));
            ui::label(c, ui::Rect{card.view.x, y, key_w, lh_md}, r.k, secondary);
            (void)ui::paragraph(c, ui::Rect{card.view.x + key_w + t.size("space.3"), y, val_w, hgt}, r.v, r.missing ? secondary : body);
            y += hgt + t.size("space.2");
        }
        if (!warn_line.empty()) (void)ui::paragraph(c, ui::Rect{card.view.x, y + t.size("space.2"), card.view.w, 80.0f}, warn_line, warning);
        ui::end_scroll(c, card);
    }

    // 2d. Bottom bar: the recommended nations (a stated criterion) and the commands.
    const ui::Rect bottom = box_of(l.bottom);
    c.block("start.bottom", bottom);
    c.fill(bottom, t.color("surface.primary", 0.96f), t.size("radius.control"));
    c.frame(bottom, t.size("border.hairline"), t.color("line.subtle"), t.size("radius.control"));
    const ui::Rect bi = ui::inset(bottom, ui::Insets::all(t.size("space.4")));
    ui::label(c, ui::Rect{bi.x, bi.y, 120.0f, lh_md}, "Consigliati", ui::text_style(c, ui::Face::UiBold, "font.md", "text.gold"));
    ui::label(c, ui::Rect{bi.x + 120.0f, bi.y, bi.w - 120.0f, lh_md},
              "con almeno " + std::to_string(start_rules_ ? start_rules_->min_provinces : 0) + " province e un simbolo documentato (data/rules/start_screen.json)", secondary);
    // Commands, right to left; the reason "Gioca" is off, above them.
    const game::NationEntry* chosen = start_catalog_.find(chosen_tag_);
    const bool save_mode = start_save_ >= 0 && start_save_ < static_cast<int>(saves_.size());
    const bool can_play = save_mode ? saves_[static_cast<std::size_t>(start_save_)].loadable : (chosen && chosen->playable);
    std::string why = start_notice_;
    if (why.empty() && !can_play) why = save_mode ? "Salvataggio non caricabile." : chosen ? chosen->name + ": " + chosen->blocked_reason : "Scegli una nazione per iniziare.";
    const float ch = t.size("control.prominent");
    float x = bi.x + bi.w;
    const auto command = [&](const char* id, const std::string& label, ui::ButtonStyle style, bool enabled, const std::string& reason, const std::string& what) {
        const float bw = c.text_width(ui::Face::UiBold, t.size("font.md"), label) + t.size("space.6") * 2;
        ui::ButtonOptions o = ui::ButtonOptions::of(style);
        o.enabled = enabled;
        o.reason = reason;
        o.description = what;
        x -= bw;
        const bool hit = ui::button(c, id, label, ui::Rect{x, bi.y + bi.h - ch, bw, ch}, o);
        x -= t.size("space.3");
        return hit;
    };
    if (command("start.play", save_mode ? "Carica" : "Gioca", ui::ButtonStyle::Primary, can_play, why,
                save_mode ? "Carica la partita salvata scelta." : "Avvia la partita con la nazione scelta, dallo scenario riletto da capo."))
        start_deferred_ = [this] { (void)start_play(); };
    if (command("start.back", "Indietro", ui::ButtonStyle::Secondary, true, "", start_from_scenarios_ ? "Torna agli scenari." : "Torna al menu principale."))
        start_deferred_ = [this] { close_start_screen(); };
    if (command("start.random", "Nazione casuale", ui::ButtonStyle::Secondary, start_catalog_.playable_count() > 0, "Nessuna nazione avviabile in questo scenario.",
                "Una nazione avviabile a caso (sequenza riproducibile)."))
        start_select_nation(game::random_nation(start_catalog_, start_random_seed_++), true);
    const float commands_x = x;
    if (!why.empty()) {
        const float ww = bi.x + bi.w - commands_x - t.size("space.3");
        (void)ui::paragraph(c, ui::Rect{commands_x + t.size("space.3"), bi.y + lh_md + t.size("space.1"), ww, bi.h - ch - lh_md - t.size("space.2")}, why, warning);
    }
    // The recommended nations, as many as fit left of the commands.
    const float cs = std::min(64.0f, bi.h - lh_md - t.size("space.2") - lh_sm - 4.0f);
    float cx = bi.x;
    const float cy = bi.y + lh_md + t.size("space.2");
    for (const std::string& tag : start_recommended_) {
        if (cx + cs > commands_x - t.size("space.4")) break;
        const std::string id = "start.recommended." + tag;
        const ui::Rect b{cx, cy, cs, cs + lh_sm};
        const ui::Interaction in = c.interact(id, b);
        const bool on = tag == chosen_tag_;
        if (on || in.hovered) c.fill(b, t.color(on ? "surface.secondary" : "button.secondary.hover"), t.size("radius.control"));
        if (on) c.fill(ui::Rect{b.x, b.y + b.h - 2.0f, b.w, 2.0f}, t.color("accent.gold"));
        emblem(tag, ui::Rect{b.x + 8.0f, b.y + 4.0f, cs - 16.0f, cs - 12.0f}, false);
        ui::label(c, ui::Rect{b.x, b.y + cs - 6.0f, b.w, lh_sm}, tag, ui::text_style(c, ui::Face::UiBold, "font.xs", on ? "text.gold" : "text.secondary", ui::Align::Center));
        ui::focus_ring(c, id, b);
        ui::TooltipContent tip;
        if (const game::NationEntry* e = start_catalog_.find(tag)) tip.title = e->name;
        c.tooltip(id, std::move(tip));
        if (in.triggered()) {
            c.cue("ui.select");
            start_select_nation(tag, true);
        }
        cx += cs + 8.0f;
    }
    if (start_recommended_.empty()) ui::label(c, ui::Rect{bi.x, cy, commands_x - bi.x, lh_md}, "Nessuna nazione soddisfa il criterio in questo scenario.", secondary);

    // 2e. The province under the cursor, over the map only: the components' tooltip.
    if (start_hover_.province && !start_tooltip_.empty()) {
        ui::TooltipContent tip;
        tip.title = start_tooltip_.front();
        tip.rows.assign(start_tooltip_.begin() + 1, start_tooltip_.end());
        c.cursor_tooltip(std::move(tip));
    }
}

// The tooltip of a province: its name, its holder, an occupier if any, from the scenario data.
void Application::start_update_tooltip() {
    start_tooltip_.clear();
    if (!start_hover_.province || !campaign_) return;
    const world::ProvinceRecord& p = world_->provinces[*start_hover_.province];
    start_tooltip_.push_back(p.name);
    const world::ProvinceState* ps = campaign_->state(p.id);
    const world::Nation* owner = ps && !ps->owner.empty() ? campaign_->nation(ps->owner) : nullptr;
    // Phase 4.7: outside the scenario is not "without holder" (game::classify_pick says the same on a click).
    if (!ps) start_tooltip_.push_back("fuori dallo scenario: non descritta dai suoi dati");
    else start_tooltip_.push_back(owner ? "Stato: " + owner->name : "nessuno Stato la governa nel " + campaign_->start_date.substr(0, 4));
    if (owner && owner->capital == p.id) start_tooltip_.push_back("capitale dello Stato");
    if (ps && !ps->controller.empty() && ps->controller != ps->owner)
        if (const world::Nation* c = campaign_->nation(ps->controller)) start_tooltip_.push_back("controllata da " + c->name);
}

// --- input -----------------------------------------------------------------------------------
// Phase 2.14: the components first (panels, lists, the search field, the buttons: InputRouter, focus and Tab); what
// they leave is the map's: drag, wheel, a click on a province.

bool Application::start_handle(const SDL_Event& event) {
    const bool taken = ui_handle(event);
    const float ps = pixel_scale_;
    switch (event.type) {
        case SDL_EVENT_KEY_DOWN:
            if (taken) return true;
            if (event.key.key == SDLK_ESCAPE) {
                // Phase 4.7: first the highlighted state goes, then the screen.
                if (game::on_escape(country_selection_) == game::EscapeAction::ClearHighlight) {
                    country_selection_.clear();
                    chosen_tag_.clear();
                    state_ = {};
                    update_state_highlight();
                    start_notice_.clear();
                } else {
                    close_start_screen();
                }
            } else if (event.key.key == SDLK_DOWN || event.key.key == SDLK_UP) {
                // Phase 4.7: the next or previous state of the list as it is filtered and ordered.
                const std::string next = game::step_nation(start_catalog_, start_rows_, country_selection_.highlighted, event.key.key == SDLK_DOWN ? 1 : -1);
                if (!next.empty() && next != country_selection_.highlighted) start_select_nation(next, true);
            } else if (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER) {
                (void)start_play();
            } else if (event.key.key == SDLK_H) {
                start_fit_view();
            }
            return true;
        case SDL_EVENT_MOUSE_WHEEL:
            if (!taken && event.wheel.y != 0.0f)
                camera_->zoom_at(geo::Vec2{event.wheel.mouse_x * ps, event.wheel.mouse_y * ps}, std::pow(1.2, static_cast<double>(event.wheel.y)));
            return true;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            dragging_ = !taken;  // a press on a panel belongs to the panel: no map drag starts there
            if (dragging_) start_click_.press(event.button.x, event.button.y);
            return true;
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            const bool from_map = dragging_;
            dragging_ = false;
            const bool click = start_click_.release();  // a press that moved is a drag: it selects nothing
            if (taken || !from_map || event.button.button != SDL_BUTTON_LEFT || !click || !campaign_) return true;
            // On the map (phase 4.7): what the point is in the scenario. Only a state of the scenario is highlighted;
            // the sea, a province the scenario leaves without holder and one outside it are said, never chosen.
            const game::PickResult pick = query_->pick(to_lonlat(event.button.x, event.button.y));
            const game::CountryPick what = game::classify_pick(*campaign_, *world_, start_catalog_, pick);
            if (what.scope == game::PickScope::State) {
                play_cue("ui.select");
                start_select_nation(what.tag, false);
                state_.province = what.province;  // the card follows the province clicked
                start_notice_ = what.message;     // empty for a state that can start a campaign
            } else {
                start_notice_ = what.message;
            }
            return true;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            start_mouse_x_ = event.motion.x * ps;
            start_mouse_y_ = event.motion.y * ps;
            if (dragging_ && start_click_.move(event.motion.x, event.motion.y)) camera_->pan_pixels(event.motion.xrel * ps, event.motion.yrel * ps);
            start_hover_ = taken ? game::PickResult{} : query_->pick(to_lonlat(event.motion.x, event.motion.y));
            start_update_tooltip();
            return true;
        }
        default: return taken;
    }
}

}  // namespace aeternum::app

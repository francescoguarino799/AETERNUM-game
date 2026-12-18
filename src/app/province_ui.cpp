// The province panel (phase 2.6, docs/interface.md): the province chosen on the map, with whose it is, what the
// territory and the game say of it, its military situation, its geography and its neighbours. A side panel of src/ui on
// the left edge, between the navigation column and the minimap; its content is game::province_view, rebuilt only when
// the province, the day or the campaign log change. Every row is a value of the data: what is missing is said once.
#include <algorithm>
#include <iostream>

#include "app/application.hpp"
#include "ui/components.hpp"

namespace aeternum::app {

void Application::select_province(std::uint32_t index, bool centre) {
    if (!world_ || index >= world_->provinces.size()) return;
    const world::ProvinceRecord& p = world_->provinces[index];
    selection_ = game::PickResult{game::PickKind::Province, world::layer_id::kProvinces, p.feature, index, std::nullopt};
    selection_point_ = p.label_point;
    has_selection_ = true;
    province_selected_ = index;
    province_panel_open_ = true;
    // The left side holds one thing at a time: the province, the journal, an army or a battle.
    journal_open_ = false;
    chronicle_open_ = false;
    selected_army_ = 0;
    selected_battle_ = 0;
    selected_siege_.clear();
    if (ui_) ui_->state("province.page").scroll = 0;
    // An open national panel follows the province's state (as before the phase); a closed one stays closed.
    if (state_.open) {
        const game::StateSelection picked = game::select_state(campaign_ ? &*campaign_ : nullptr, *world_, selection_);
        if (picked.open) {
            state_ = picked;
            card_tab_request_ = "Panoramica";
            reset_card_scroll();
            update_state_highlight();
        }
    }
    if (centre && projection_ && camera_) {
        const geo::Vec2 at = projection_->forward(p.label_point);
        const geo::Vec2 s = to_screen(p.label_point);
        const auto w = static_cast<double>(camera_->viewport_width()), h = static_cast<double>(camera_->viewport_height());
        if (s.x < w * 0.25 || s.x > w * 0.85 || s.y < h * 0.15 || s.y > h * 0.85) camera_->set_center(at);
    }
}

void Application::close_province_panel(bool keep_selection) {
    province_panel_open_ = false;
    if (keep_selection) return;
    province_selected_.reset();
    if (selection_.kind == game::PickKind::Province || selection_.kind == game::PickKind::Lake) has_selection_ = false;
}

const game::ProvinceView& Application::province_model(std::uint32_t index, ProvinceCache& cache) {
    const std::size_t log = sim_ ? sim_->state().log.size() : 0;
    const int day = sim_ ? sim::to_serial(sim_->state().date()) : 0;
    const std::string player = sim_ ? sim_->state().player : std::string{};
    if (cache.built && cache.index == index && cache.log == log && cache.day == day && cache.player == player) return cache.view;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    if (!environment_tried_) {
        environment_tried_ = true;
        std::string error;
        if (auto env = world::read_environment(options_.root / "data/geo/build/environment.aeenv", error)) environment_ = std::move(*env);
        else std::cerr << "AETERNUM: province geography not available (" << error << ")\n";
    }
    const game::ProvinceContext ctx{*world_,
                                    campaign_,
                                    sim_ ? &sim_->state() : nullptr,
                                    economy_rules_ ? &*economy_rules_ : nullptr,
                                    military_rules_ ? &*military_rules_ : nullptr,
                                    environment_ ? &*environment_ : nullptr,
                                    player};
    cache.view = game::province_view(ctx, index);
    cache.index = index;
    cache.log = log;
    cache.day = day;
    cache.player = player;
    cache.built = true;
    province_view_ms_ = static_cast<double>(SDL_GetPerformanceCounter() - t0) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
    return cache.view;
}

void Application::draw_province_panel() {
    province_panel_ms_ = 0;
    province_box_ = {0, 0, 0, 0};
    province_on_right_ = false;
    if (!ui_ || !world_ || !province_panel_open_ || !province_selected_ || editing()) return;
    // An army, a battle or the journal take the left side while they are open; the province comes back after.
    if (journal_open_ || chronicle_open_ || selected_army_ != 0 || selected_battle_ != 0 || !selected_siege_.empty()) return;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const game::ProvinceView& v = province_model(*province_selected_, panel_province_);
    if (!v.valid) return;

    // The column: after the navigation column, from under the bar to above the minimap. Below 1600 logical units only one
    // side panel is open at a time, so it takes the right edge at full height (where the national panel would be), and
    // the minimap and the left side stay free; above, the left side, so the national panel can stand beside it.
    const ui::Rect vp = c.viewport();
    province_on_right_ = chrome_.single_panel;
    const float x0 = province_on_right_ ? 0.0f : chrome_.rail.x1 + t.size("space.2"), top = chrome_.top_bar.y1 + t.size("space.2");
    const float bottom = province_on_right_ ? vp.h - t.size("space.2") : chrome_.minimap_frame.y0 - t.size("space.2");
    if (bottom - top < 160) return;  // nothing readable fits (a window far below the minimum)
    ui::SidePanelSpec spec;
    spec.title = v.name;
    spec.subtitle = v.owner.empty() ? std::string("Nessuno Stato titolare") : v.owner_name + (v.capital ? " · capitale" : "");
    spec.edge = province_on_right_ ? ui::Edge::Right : ui::Edge::Left;
    spec.default_width = 360;
    spec.min_width = 300;
    spec.max_width = 440;
    spec.close_command = "game.back";
    if (!v.owner.empty())
        if (const EmblemTexture* image = state_mark(v.owner, true); image != nullptr && image->texture != 0) {  // phase 2.12.1: or the provisional mark
            spec.emblem = image->texture;
            spec.emblem_plate = symbol_plate(v.owner);  // phase 2.12.2
            spec.emblem_aspect = image->height > 0 ? static_cast<float>(image->width) / static_cast<float>(image->height) : 1.5f;
        }
    const ui::Layer was = c.layer();
    c.set_layer(ui::Layer::Panel);
    const ui::SidePanel panel = ui::side_panel(c, "province", ui::Rect{x0, top, vp.w - x0 - (province_on_right_ ? t.size("space.2") : 0.0f), bottom - top}, spec);
    const float s = c.scale();
    province_box_ = {panel.frame.x * s, panel.frame.y * s, (panel.frame.x + panel.frame.w) * s, (panel.frame.y + panel.frame.h) * s};
    panel_blockers_.push_back(province_box_);  // labels keep clear
    if (panel.closed) {
        close_province_panel();
        c.set_layer(was);
        return;
    }
    if (panel.collapsed) {
        c.set_layer(was);
        return;
    }
    ui::Rect body = panel.body;
    const float gap = t.size("space.2"), body_size = t.size("font.md"), note_size = t.size("font.sm"), small = t.size("font.xs");
    const float lh = c.line_height(ui::Face::Ui, body_size), note_lh = c.line_height(ui::Face::Ui, note_size);

    // Where it is, and the state of control: words, not only colours.
    {
        std::string where = v.place;
        if (v.own) where += " · il tuo Stato";
        const ui::Rect line = ui::take_top(body, c.line_height(ui::Face::UiBold, small), gap);
        ui::label(c, line, where, ui::text_style(c, ui::Face::UiBold, "font.xs", "text.secondary"), "province.place");
        if (v.occupied) {
            const ui::Rect occ = ui::take_top(body, lh, gap);
            c.icon("status.warning", ui::Rect{occ.x, occ.y + (lh - 16) * 0.5f, 16, 16}, t.color("status.warning"));
            ui::label(c, ui::Rect{occ.x + 22, occ.y, occ.w - 22, lh}, "Occupata da " + v.controller_name, ui::text_style(c, ui::Face::UiBold, "font.md", "status.warning"),
                      "province.occupied");
        }
    }
    // Actions: the state's panel, and the view on the province.
    {
        const ui::Rect row = ui::take_top(body, t.size("control.compact"), t.size("space.3"));
        ui::ButtonOptions open = ui::ButtonOptions::of(ui::ButtonStyle::Secondary);
        open.enabled = !v.owner.empty();
        open.reason = "Nessuno Stato titolare nello scenario.";
        open.icon = "nav.government";
        open.description = v.owner.empty() ? std::string() : "Il pannello di " + v.owner_name + ".";
        const float bw = std::min(row.w * 0.6f, c.text_width(ui::Face::UiBold, note_size, "Apri lo Stato") + 2 * t.size("space.3") + t.size("icon.sm") + gap);
        if (ui::button(c, "province.open_state", "Apri lo Stato", ui::Rect{row.x, row.y, bw, row.h}, open)) {
            const std::string owner = v.owner;
            open_nation_panel(owner, "Panoramica");
        }
        ui::ButtonOptions view = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        view.icon = "minimap.world";
        view.description = "Porta la vista sulla provincia.";
        const float vw = c.text_width(ui::Face::UiBold, note_size, "Inquadra") + 2 * t.size("space.3") + t.size("icon.sm") + gap;
        if (ui::button(c, "province.focus", "Inquadra", ui::Rect{row.x + bw + gap, row.y, vw, row.h}, view) && projection_) {
            camera_->set_center(projection_->forward(world_->provinces[v.index].label_point));
        }
        // ED-3.7: the whole history of the province, in the world chronicle.
        ui::ButtonOptions hist = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        hist.icon = "nav.chronicle";
        hist.enabled = sim_.has_value();
        hist.reason = "Nessuna campagna in corso.";
        hist.description = "La cronologia del mondo, ristretta a questa provincia.";
        hist.description = "Cronologia: la storia della provincia nella cronologia del mondo (L).";
        const float hx = row.x + bw + gap + vw + gap;
        if (hx + row.h <= row.x + row.w && ui::icon_button(c, "province.chronicle", "nav.chronicle", ui::Rect{hx, row.y, row.h, row.h}, hist)) {
            const std::string id = v.id;
            open_chronicle({}, id);
        }
    }

    // The sections, measured then drawn (the same arithmetic), in a scroll area.
    struct Section {
        const char* title;
        const std::vector<game::ProvinceFact>* facts;
    };
    // Phase 2.7: what the thematic map in view tells of this province (it was a part of the national panel's
    // "Provincia" tab), first; on the map of the evolution, the development through the game with its chart and spans.
    std::vector<game::ProvinceFact> theme_facts, evolution_facts;
    std::string theme_title;
    game::CardChart evolution_chart;
    if (thematic_ && campaign_) {
        const game::ThemeContext tctx{*world_, campaign_, sim_ ? &sim_->state() : nullptr, economy_rules_ ? &*economy_rules_ : nullptr};
        theme_title = std::string("Mappa: ") + game::theme_name(thematic_->theme);
        for (const game::CardRow& r : game::theme_rows(thematic_->theme, tctx, v.index))
            theme_facts.push_back({"minimap.legend", r.label, r.value, r.note, r.tip, r.missing});
        if (thematic_->theme == game::Theme::Evolution && sim_) {
            const game::CardSection evo = game::evolution_section(sim_->state(), *campaign_, v.id, history_range_, evolution_chart);
            for (const game::CardRow& r : evo.rows) evolution_facts.push_back({"", r.label, r.value, r.note, r.tip, r.missing});
        }
    }
    // ED-3.7: the last facts of the province in the world chronicle (the names of their day).
    std::vector<game::ProvinceFact> history_facts;
    if (sim_ && sim_->state().chronicle.built) {
        const sim::GameState& gs = sim_->state();
        sim::ChronicleQuery q;
        q.province = v.id;
        q.newest_first = true;
        const sim::ChroniclePage page = sim::query_chronicle(gs, q, 0, 8);
        for (const sim::ChronicleEvent* e : page.events)
            history_facts.push_back({"", sim::format_it(sim::from_serial(e->day)), sim::chronicle_title(gs, *e),
                                     sim::chronicle_category_name(e->category) + " · " + sim::chronicle_importance_name(e->importance), "", false});
        if (page.total > page.events.size())
            history_facts.push_back({"", "Altri eventi", std::to_string(page.total - page.events.size()) + " più antichi", "nella cronologia (pulsante «Cronologia»)", "", false});
        if (history_facts.empty()) history_facts.push_back({"", "Nessun evento", "la cronologia non registra fatti di questa provincia", "", "", true});
    }
    const Section sections[] = {{theme_title.c_str(), &theme_facts},       {"Evoluzione dello sviluppo", &evolution_facts},
                                {"Territorio", &v.territory},              {"Economia", &v.economy},
                                {"Situazione militare", &v.military},      {"Storia della provincia", &history_facts},
                                {"Geografia", &v.geography}};
    const ui::TextStyle head_style = ui::text_style(c, ui::Face::UiBold, "font.lg", "text.gold");
    const ui::TextStyle label_style = ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary");
    const float head_h = c.line_height(ui::Face::UiBold, head_style.size, "title") + t.size("space.1");
    const float icon = t.size("icon.sm");
    const auto lay = [&](const ui::Rect& area, float offset, bool draw) {
        float y = area.y - offset;
        const auto visible = [&](float y0, float h) { return y0 + h >= area.y && y0 <= area.y + area.h; };
        const float label_w = std::clamp(area.w * 0.36f, 96.0f, 150.0f), value_x = area.x + icon + gap + label_w;
        const float value_w = std::max(40.0f, area.x + area.w - value_x);
        int k = 0;
        const auto heading = [&](const std::string& title) {
            if (draw && visible(y, head_h)) {
                ui::label(c, ui::Rect{area.x, y, area.w, head_h}, title, head_style);
                c.fill(ui::Rect{area.x, y + head_h - 1, area.w, 1}, t.color("line.subtle"));
            }
            y += head_h + t.size("space.1");
        };
        for (const Section& sec : sections) {
            if (sec.facts->empty()) continue;
            heading(sec.title);
            if (sec.facts == &evolution_facts) {
                // The chart, then the three spans (the one shown is off, and says so).
                const float chart_h = 84;
                if (evolution_chart.points.size() >= 2) {
                    if (draw && visible(y, chart_h)) {
                        const ui::Rect box{area.x, y, area.w, chart_h};
                        c.fill(box, t.color("surface.sunken"), t.size("radius.control"));
                        ui::ChartSeries series{{}, t.color("accent.gold")};
                        for (const auto& [day, value] : evolution_chart.points) series.values.push_back(static_cast<float>(value));
                        ui::line_chart(c, ui::inset(box, ui::Insets::all(t.size("space.2"))), {series});
                    }
                    y += chart_h + t.size("space.2");
                }
                const float bh = t.size("control.compact");
                if (draw && visible(y, bh)) {
                    struct Span {
                        const char* id;
                        const char* label;
                        game::HistoryRange range;
                    };
                    const Span spans[] = {{"view:range:game", "Intera partita", game::HistoryRange::Game},
                                          {"view:range:10y", "Ultimi 10 anni", game::HistoryRange::TenYears},
                                          {"view:range:1y", "Ultimo anno", game::HistoryRange::OneYear}};
                    float bx = area.x;
                    for (const Span& sp : spans) {
                        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
                        o.selected = history_range_ == sp.range;
                        o.description = "L'intervallo del grafico e degli avvenimenti.";
                        const float bw = c.text_width(ui::Face::UiBold, note_size, sp.label) + 2 * t.size("space.2");
                        if (ui::button(c, std::string("province.span.") + sp.id, sp.label, ui::Rect{bx, y, bw, bh}, o)) run_card_button(sp.id);
                        bx += bw + t.size("space.1");
                    }
                }
                y += bh + t.size("space.2");
            }
            for (const game::ProvinceFact& f : *sec.facts) {
                const std::string id = "province.fact." + std::to_string(k++);
                const auto value_lines = c.wrap(ui::Face::Ui, body_size, f.value, value_w);
                const auto note_lines = f.note.empty() ? std::vector<std::string>{} : c.wrap(ui::Face::Ui, note_size, f.note, value_w);
                const auto label_lines = c.wrap(ui::Face::Ui, note_size, f.label, label_w - gap);
                const float h = std::max(lh * static_cast<float>(std::max<std::size_t>(1, value_lines.size())) + note_lh * static_cast<float>(note_lines.size()),
                                         note_lh * static_cast<float>(label_lines.size())) +
                                t.size("space.2");
                if (draw && visible(y, h)) {
                    const ui::Rect row{area.x, y, area.w, h};
                    if (!f.tip.empty()) {
                        const ui::Interaction in = c.interact(id, row, true, false);
                        if (in.hovered) c.fill(row, t.color("surface.raised"), t.size("radius.control"));
                        ui::TooltipContent tip;
                        tip.title = f.label;
                        tip.text = f.tip;
                        c.tooltip(id, std::move(tip));
                    }
                    if (!f.icon.empty()) c.icon(f.icon, ui::Rect{area.x, y + (lh - icon) * 0.5f, icon, icon}, t.color("accent.gold"));
                    float ly = y;
                    for (const std::string& l : label_lines) {
                        c.text(ui::Face::Ui, note_size, l, area.x + icon + gap, c.centred_baseline(ui::Face::Ui, note_size, ly, ly == y ? lh : note_lh), label_style.color);
                        ly += ly == y ? lh : note_lh;
                    }
                    float vy = y;
                    const ui::Rgba vc = t.color(f.missing ? "text.disabled" : "text.primary");
                    for (const std::string& l : value_lines) {
                        c.text(ui::Face::Ui, body_size, l, value_x, c.centred_baseline(ui::Face::Ui, body_size, vy, lh), vc, true);
                        vy += lh;
                    }
                    for (const std::string& l : note_lines) {
                        c.text(ui::Face::Ui, note_size, l, value_x, c.centred_baseline(ui::Face::Ui, note_size, vy, note_lh), t.color("text.secondary"));
                        vy += note_lh;
                    }
                }
                y += h;
            }
            if (sec.facts == &v.geography && !v.seas.empty()) {
                std::string seas;
                for (const std::string& name : v.seas) seas += (seas.empty() ? "" : ", ") + name;
                const auto lines = c.wrap(ui::Face::Ui, body_size, seas, value_w);
                const float h = lh * static_cast<float>(lines.size()) + t.size("space.2");
                if (draw && visible(y, h)) {
                    c.text(ui::Face::Ui, note_size, "Mari costieri", area.x + icon + gap, c.centred_baseline(ui::Face::Ui, note_size, y, lh), label_style.color);
                    float vy = y;
                    for (const std::string& l : lines) {
                        c.text(ui::Face::Ui, body_size, l, value_x, c.centred_baseline(ui::Face::Ui, body_size, vy, lh), t.color("text.primary"));
                        vy += lh;
                    }
                }
                y += h;
            }
            y += gap;
        }
        // Neighbours: each a row that selects it on the map (Tab, Enter), its holder, and occupation in words.
        if (!v.neighbours.empty()) {
            heading("Province confinanti (" + std::to_string(v.neighbours.size()) + ")");
            const float rh = lh + note_lh + t.size("space.2");
            for (std::size_t i = 0; i < v.neighbours.size(); ++i) {
                const game::ProvinceNeighbour& n = v.neighbours[i];
                if (draw && visible(y, rh)) {
                    const std::string id = "province.neighbour." + std::to_string(i);
                    const ui::Rect row{area.x, y, area.w, rh};
                    const ui::Interaction in = c.interact(id, row, true, true);
                    if (in.hovered) c.fill(row, t.color("surface.raised"), t.size("radius.control"));
                    const bool same = !n.owner.empty() && n.owner == v.owner;
                    // A small square in the holder's colour, and the words: the colour is never the only sign.
                    if (const world::Nation* nation = campaign_ && !n.owner.empty() ? campaign_->nation(n.owner) : nullptr)
                        c.fill(ui::Rect{area.x + 3, y + (lh - 10) * 0.5f, 10, 10}, ui::Rgba{nation->color[0], nation->color[1], nation->color[2], 255});
                    c.frame(ui::Rect{area.x + 3, y + (lh - 10) * 0.5f, 10, 10}, 1, t.color("line.subtle"));
                    c.text(ui::Face::UiBold, body_size, c.ellipsize(ui::Face::UiBold, body_size, n.name, area.w - icon - gap - 24), area.x + icon + gap,
                           c.centred_baseline(ui::Face::UiBold, body_size, y, lh), t.color("text.primary"));
                    c.icon("nav.next", ui::Rect{area.x + area.w - 18, y + (lh - 16) * 0.5f, 16, 16}, t.color("text.secondary"));
                    std::string who = n.owner.empty() ? std::string("nessuno Stato titolare") : (same ? "stesso Stato" : n.owner_name);
                    if (n.occupied) who += " · occupata da " + n.controller_name;
                    c.text(ui::Face::Ui, note_size, c.ellipsize(ui::Face::Ui, note_size, who, area.w - icon - gap), area.x + icon + gap,
                           c.centred_baseline(ui::Face::Ui, note_size, y + lh, note_lh), t.color(n.occupied ? "status.warning" : "text.secondary"));
                    ui::focus_ring(c, id, row);
                    ui::TooltipContent tip;
                    tip.title = n.name;
                    tip.text = who;
                    tip.consequence = "Un clic la seleziona sulla mappa.";
                    c.tooltip(id, std::move(tip));
                    if (in.triggered()) {
                        const std::uint32_t next = n.index;
                        select_province(next, true);
                    }
                }
                y += rh;
            }
        }
        return y + offset - area.y;
    };
    const float content = lay(ui::Rect{body.x, body.y, ui::scroll_view_width(body.w), body.h}, 0.0f, false);
    const ui::Scroll scroll = ui::begin_scroll(c, "province.page", body, content);
    lay(scroll.view, scroll.offset, true);
    ui::end_scroll(c, scroll);
    c.set_layer(was);
    province_panel_ms_ = static_cast<double>(SDL_GetPerformanceCounter() - t0) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
}

}  // namespace aeternum::app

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

namespace aeternum::app {

namespace {

constexpr render::Rgba kPanel{16, 13, 10, 236};
constexpr render::Rgba kPanelSoft{24, 19, 14, 226};
constexpr render::Rgba kRule{122, 92, 50, 255};
constexpr render::Rgba kGoldS{196, 160, 88, 255};
constexpr render::Rgba kGoldBright{226, 196, 128, 255};
constexpr render::Rgba kInk{236, 224, 196, 255};
constexpr render::Rgba kInkDim{170, 158, 128, 255};
constexpr render::Rgba kInkFaint{118, 108, 88, 255};
constexpr render::Rgba kWarnS{224, 132, 104, 255};
constexpr render::Rgba kSelected{58, 44, 26, 240};
constexpr render::Rgba kButtonS{34, 27, 19, 245};
constexpr render::Rgba kPlay{122, 32, 26, 250};

bool inside(const game::ScreenBox& b, float x, float y) { return x >= b.x0 && x < b.x1 && y >= b.y0 && y < b.y1; }

}  // namespace

// --- opening and closing ---------------------------------------------------------------------

void Application::open_start_screen() {
    geo::IssueLog log;
    scenarios_ = game::list_scenarios(options_.root, log);
    if (!start_rules_) {
        geo::IssueLog rlog;
        start_rules_ = game::load_start_screen_rules(options_.root / "data/rules/start_screen.json", rlog);
        if (!start_rules_) start_rules_ = game::StartScreenRules{};  // the documented defaults
    }
    saves_ = sim::list_saves(saves_dir_);
    scene_ = Scene::Start;
    start_tab_ = 1;
    start_save_ = -1;
    start_notice_.clear();
    start_filter_ = {};
    start_search_focus_ = false;
    dragging_ = false;
    int index = 0;
    for (std::size_t i = 0; i < scenarios_.size(); ++i)
        if (scenarios_[i].id == options_.campaign) index = static_cast<int>(i);
    start_select_scenario(index);
    SDL_StartTextInput(window_);
    std::cout << "start screen opened: " << start_catalog_.entries().size() << " nations, " << start_catalog_.playable_count() << " playable" << std::endl;
}

void Application::close_start_screen() {
    SDL_StopTextInput(window_);
    // The map goes back to the campaign of the game (or of the menu): nothing of it was touched.
    start_preview_.reset();
    campaign_ = sim_ ? &sim_->state().campaign : nullptr;
    label_blockers_.clear();
    state_ = {};
    has_selection_ = false;
    apply_mode(render::MapMode::Political);
    open_menu();
}

void Application::start_select_scenario(int index) {
    if (scenarios_.empty()) {
        start_notice_ = "Nessuno scenario in data/campaigns.";
        return;
    }
    scenario_index_ = std::clamp(index, 0, static_cast<int>(scenarios_.size()) - 1);
    const std::string& id = scenarios_[static_cast<std::size_t>(scenario_index_)].id;
    geo::IssueLog log;
    start_preview_ = world::load_campaign(options_.root / "data/campaigns" / id / "campaign.json", log);
    if (!start_preview_) {
        start_notice_ = "Scenario non leggibile: " + id;
        return;
    }
    // The map shows the scenario as its file describes it.
    campaign_ = &*start_preview_;
    state_ = {};
    has_selection_ = false;
    chosen_tag_.clear();
    apply_mode(render::MapMode::Political);
    start_catalog_ = game::NationCatalog::build(*start_preview_);
    start_recommended_ = game::recommended_nations(start_catalog_, heraldry_ ? &*heraldry_ : nullptr, *start_rules_);
    start_refilter();
    camera_->fit_world();
    camera_->set_center(geo::Vec2{10.0, 25.0});
}

void Application::start_refilter() {
    start_rows_ = start_catalog_.filter(start_filter_);
    start_scroll_ = 0;
}

// A nation chosen in the list, on the map or among the recommended: its card,
// its territory outlined; the camera moves only when asked (list and shortcuts).
void Application::start_select_nation(const std::string& tag, bool centre) {
    const world::Nation* n = campaign_ ? campaign_->nation(tag) : nullptr;
    if (!n) return;
    chosen_tag_ = tag;
    start_save_ = -1;
    start_notice_.clear();  // an earlier refusal was about another choice
    // The province the card follows: the capital, otherwise any province held.
    std::optional<std::uint32_t> province;
    for (std::uint32_t i = 0; i < world_->provinces.size(); ++i) {
        const auto* p = campaign_->state(world_->provinces[i].id);
        if (!p || p->owner != tag) continue;
        if (!province || world_->provinces[i].id == n->capital) province = i;
        if (world_->provinces[i].id == n->capital) break;
    }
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
    const game::NationEntry* e = start_catalog_.find(chosen_tag_);
    if (!e) {
        start_notice_ = "Scegli una nazione sulla mappa o nell'elenco.";
        return false;
    }
    if (!e->playable) {
        start_notice_ = e->name + ": " + e->blocked_reason;
        return false;
    }
    // The one start of a campaign: it reloads the scenario from its file and sets the player.
    const std::string tag = chosen_tag_;
    if (!start_campaign()) {
        start_notice_ = menu_notice_.empty() ? std::string("Avvio non riuscito") : menu_notice_;
        // Back to a coherent screen: the scenario preview again, the same choice.
        scene_ = Scene::Start;
        start_select_scenario(scenario_index_);
        start_select_nation(tag, false);
        return false;
    }
    // campaign_ now points into the new game: the preview can go.
    SDL_StopTextInput(window_);
    start_preview_.reset();
    label_blockers_.clear();
    return true;
}

// --- layout ----------------------------------------------------------------------------------

Application::StartLayout Application::start_layout() const {
    const float w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    StartLayout l;
    l.s = std::clamp(std::min(w / 1920.0f, h / 1080.0f), 0.62f, 2.0f);
    const float s = l.s, m = 14 * s;
    l.top = {0, 0, w, 58 * s};
    l.left = {m, l.top.y1 + m, m + std::min(400 * s, w * 0.27f), h - m};
    l.right = {w - m - std::min(430 * s, w * 0.29f), l.top.y1 + m, w - m, h - 150 * s - 2 * m};
    l.bottom = {l.left.x1 + m, h - 150 * s - m, w - m, h - m};
    return l;
}

// --- drawing ---------------------------------------------------------------------------------

void Application::draw_start() {
    const StartLayout l = start_layout();
    const float s = l.s;
    label_blockers_ = {l.top, l.left, l.right, l.bottom};
    // 1. The map of the scenario, with the political colours and its own labels.
    render::FrameOptions options;
    options.mode = mode_;
    options.detail = map::choose_detail(camera_->pixels_per_unit() / pixel_scale_);
    options.show_rivers = show_rivers_;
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

    auto panel = [&](const game::ScreenBox& b) {
        renderer_->overlay_rect(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0, kPanel);
        renderer_->overlay_rect(b.x0, b.y0, b.x1 - b.x0, 1.5f * s, kGoldS);
        renderer_->overlay_rect(b.x0, b.y1 - 1.0f * s, b.x1 - b.x0, 1.0f * s, kRule);
    };
    auto button = [&](const game::ScreenBox& b, const std::string& label, bool enabled, bool primary, std::function<void()> action) {
        renderer_->overlay_rect(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0, primary && enabled ? kPlay : kButtonS);
        const render::Rgba edge = enabled ? kGoldS : kInkFaint;
        for (const float y : {b.y0, b.y1 - 1.2f * s}) renderer_->overlay_rect(b.x0, y, b.x1 - b.x0, 1.2f * s, edge);
        for (const float x : {b.x0, b.x1 - 1.2f * s}) renderer_->overlay_rect(x, b.y0, 1.2f * s, b.y1 - b.y0, edge);
        const float size = (primary ? 20 : 16) * s;
        const float tw = ui_width(label, size, primary);
        ui_text(label, (b.x0 + b.x1 - tw) * 0.5f, b.y1 - (b.y1 - b.y0 - size * 0.7f) * 0.5f, size, enabled ? kGoldBright : kInkFaint, primary);
        if (enabled) menu_hits_.push_back({b, std::move(action)});
    };
    auto wrap = [&](const std::string& text, float width, float size) {
        std::vector<std::string> lines;
        std::string line, word;
        auto flush_word = [&] {
            if (word.empty()) return;
            const std::string candidate = line.empty() ? word : line + " " + word;
            if (!line.empty() && ui_width(candidate, size) > width) {
                lines.push_back(line);
                line = word;
            } else {
                line = candidate;
            }
            word.clear();
        };
        for (const char c : text) {
            if (c == ' ') flush_word();
            else word += c;
        }
        flush_word();
        if (!line.empty()) lines.push_back(line);
        return lines;
    };

    // 2. Top bar: title of the scenario, map controls that exist.
    panel(l.top);
    const game::ScenarioInfo* sc = scenarios_.empty() ? nullptr : &scenarios_[static_cast<std::size_t>(scenario_index_)];
    std::string title = sc ? sc->name : "Nessuno scenario";
    if (sc && start_rules_)
        if (const auto it = start_rules_->titles.find(sc->id); it != start_rules_->titles.end()) title = it->second;
    std::string upper;
    for (const char c : title) upper += static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
    const float tsize = 26 * s;
    ui_text(upper, (l.top.x0 + l.top.x1 - ui_width(upper, tsize, true)) * 0.5f, l.top.y0 + 38 * s, tsize, kGoldBright, true);
    {
        float bx = l.top.x1 - 14 * s;
        struct Control {
            std::string label;
            bool on;
            std::function<void()> act;
        };
        const std::vector<Control> controls = {
            {"Vista iniziale", false, [this] { camera_->fit_world(); camera_->set_center(geo::Vec2{10.0, 25.0}); }},
            {"Stemmi", show_emblems_, [this] { show_emblems_ = !show_emblems_; }},
            {"Nomi", options_.state_labels, [this] { options_.state_labels = !options_.state_labels; }},
            {"Fisica", mode_ == render::MapMode::Physical, [this] { apply_mode(render::MapMode::Physical); update_state_highlight(); }},
            {"Politica", mode_ == render::MapMode::Political, [this] { apply_mode(render::MapMode::Political); update_state_highlight(); }},
        };
        for (const Control& c : controls) {
            const float bw = ui_width(c.label, 15 * s) + 22 * s;
            const game::ScreenBox b{bx - bw, l.top.y0 + 13 * s, bx, l.top.y0 + 45 * s};
            renderer_->overlay_rect(b.x0, b.y0, bw, b.y1 - b.y0, c.on ? kSelected : kButtonS);
            renderer_->overlay_rect(b.x0, b.y1 - 2 * s, bw, 2 * s, c.on ? kGoldS : kRule);
            ui_text(c.label, b.x0 + 11 * s, b.y0 + 22 * s, 15 * s, c.on ? kGoldBright : kInkDim);
            menu_hits_.push_back({b, c.act});
            bx -= bw + 6 * s;
        }
        ui_text("Trascina: sposta · Rotella: zoom · Clic: scegli lo Stato", l.top.x0 + 18 * s, l.top.y0 + 36 * s, 14 * s, kInkFaint);
    }

    // 3. Left panel: scenarios, nations, saves.
    panel(l.left);
    const char* tabs[] = {"Scenari", "Nazioni", "Salvataggi"};
    {
        const float tw = (l.left.x1 - l.left.x0) / 3.0f;
        for (int i = 0; i < 3; ++i) {
            const game::ScreenBox b{l.left.x0 + tw * static_cast<float>(i), l.left.y0, l.left.x0 + tw * static_cast<float>(i + 1), l.left.y0 + 44 * s};
            const bool on = start_tab_ == i;
            if (on) renderer_->overlay_rect(b.x0, b.y1 - 2.5f * s, b.x1 - b.x0, 2.5f * s, kWarnS);
            const float lw = ui_width(tabs[i], 17 * s, true);
            ui_text(tabs[i], (b.x0 + b.x1 - lw) * 0.5f, b.y0 + 28 * s, 17 * s, on ? kGoldBright : kInkDim, true);
            menu_hits_.push_back({b, [this, i] {
                                      start_tab_ = i;
                                      start_scroll_ = 0;
                                  }});
        }
        renderer_->overlay_rect(l.left.x0, l.left.y0 + 44 * s, l.left.x1 - l.left.x0, 1 * s, kRule);
    }
    const float px = l.left.x0 + 16 * s, pw = l.left.x1 - l.left.x0 - 32 * s;
    float y = l.left.y0 + 60 * s;
    if (start_tab_ == 0) {
        for (std::size_t i = 0; i < scenarios_.size(); ++i) {
            const auto& sci = scenarios_[i];
            const game::ScreenBox row{px, y, px + pw, y + 72 * s};
            const bool on = static_cast<int>(i) == scenario_index_;
            renderer_->overlay_rect(row.x0, row.y0, pw, row.y1 - row.y0, on ? kSelected : kPanelSoft);
            if (on) renderer_->overlay_rect(row.x0, row.y0, 3 * s, row.y1 - row.y0, kGoldBright);
            ui_text(sci.name, row.x0 + 14 * s, row.y0 + 27 * s, 19 * s, on ? kGoldBright : kInk);
            ui_text(sci.start_date + " · " + std::to_string(sci.nations) + " Stati · " + (sci.status == "draft" ? "bozza" : sci.status == "demo" ? "dimostrativo" : sci.status),
                    row.x0 + 14 * s, row.y0 + 52 * s, 14 * s, kInkDim);
            menu_hits_.push_back({row, [this, i] { start_select_scenario(static_cast<int>(i)); }});
            y += 80 * s;
        }
        if (start_preview_) {
            y += 10 * s;
            ui_text("Nota sui dati dello scenario", px, y + 14 * s, 15 * s, kGoldS, true);
            y += 22 * s;
            for (const std::string& line : wrap(start_preview_->description.empty() ? "Nessuna descrizione nel file dello scenario." : start_preview_->description, pw, 14 * s)) {
                if (y > l.left.y1 - 70 * s) break;
                y += 19 * s;
                ui_text(line, px, y, 14 * s, kInkDim);
            }
            y += 30 * s;
            ui_text(std::to_string(start_catalog_.entries().size()) + " nazioni: " + std::to_string(start_catalog_.playable_count()) + " avviabili, " +
                        std::to_string(start_catalog_.entries().size() - start_catalog_.playable_count()) + " senza territorio",
                    px, y, 15 * s, kInk);
            y += 22 * s;
            ui_text("Descrizione storica: non presente nei dati.", px, y, 14 * s, kInkFaint);
        }
    } else if (start_tab_ == 1) {
        // Search box: typed text goes here (SDL text input), the list follows each letter.
        const game::ScreenBox field{px, y, px + pw, y + 36 * s};
        renderer_->overlay_rect(field.x0, field.y0, pw, field.y1 - field.y0, kPanelSoft);
        renderer_->overlay_rect(field.x0, field.y1 - 1.5f * s, pw, 1.5f * s, start_search_focus_ ? kGoldBright : kRule);
        const bool empty = start_filter_.query.empty();
        const bool caret = start_search_focus_ && (SDL_GetTicks() / 500) % 2 == 0;
        ui_text(empty && !start_search_focus_ ? std::string("Cerca per nome, sigla o capitale…") : start_filter_.query + (caret ? "|" : ""), field.x0 + 10 * s,
                field.y0 + 24 * s, 16 * s, empty && !start_search_focus_ ? kInkFaint : kInk);
        menu_hits_.push_back({field, [this] { start_search_focus_ = true; }});
        y += 46 * s;
        // Filters: values of the data only.
        const std::vector<std::string> regions = start_catalog_.regions();
        const std::string region = start_filter_.region.empty() ? "tutte le regioni" : game::region_label(start_filter_.region);
        const std::string land = start_filter_.territory == game::StartFilter::Territory::Any ? "con e senza territorio"
                                 : start_filter_.territory == game::StartFilter::Territory::WithTerritory ? "con territorio"
                                                                                                          : "senza territorio";
        const std::vector<std::pair<std::string, std::function<void()>>> chips = {
            {region,
             [this, regions] {
                 auto it = std::find(regions.begin(), regions.end(), start_filter_.region);
                 start_filter_.region = start_filter_.region.empty() ? (regions.empty() ? "" : regions.front())
                                        : (it == regions.end() || it + 1 == regions.end()) ? std::string{}
                                                                                           : *(it + 1);
                 start_refilter();
             }},
            {land,
             [this] {
                 using T = game::StartFilter::Territory;
                 start_filter_.territory = start_filter_.territory == T::Any ? T::WithTerritory : start_filter_.territory == T::WithTerritory ? T::WithoutTerritory : T::Any;
                 start_refilter();
             }},
        };
        float cx = px;
        for (const auto& [label, act] : chips) {
            const float cw = ui_width(label, 14 * s) + 18 * s;
            const game::ScreenBox b{cx, y, cx + cw, y + 26 * s};
            renderer_->overlay_rect(b.x0, b.y0, cw, b.y1 - b.y0, kButtonS);
            renderer_->overlay_rect(b.x0, b.y1 - 1.5f * s, cw, 1.5f * s, kRule);
            ui_text(label, b.x0 + 9 * s, b.y0 + 18 * s, 14 * s, kInkDim);
            menu_hits_.push_back({b, act});
            cx += cw + 6 * s;
        }
        y += 34 * s;
        ui_text(std::to_string(start_rows_.size()) + " di " + std::to_string(start_catalog_.entries().size()) + " nazioni", px, y + 14 * s, 13 * s, kInkFaint);
        y += 22 * s;
        // The list: only the rows in view are drawn.
        const float row_h = 46 * s;
        const game::ScreenBox list{px, y, px + pw, l.left.y1 - 12 * s};
        start_list_box_ = list;
        const int visible = std::max(1, static_cast<int>((list.y1 - list.y0) / row_h));
        start_scroll_ = std::clamp(start_scroll_, 0.0f, static_cast<float>(std::max(0, static_cast<int>(start_rows_.size()) - visible)));
        const int first = static_cast<int>(start_scroll_);
        if (start_rows_.empty())
            ui_text("Nessuna nazione corrisponde alla ricerca.", px, y + 26 * s, 15 * s, kInkDim);
        for (int k = 0; k < visible && first + k < static_cast<int>(start_rows_.size()); ++k) {
            const game::NationEntry& e = start_catalog_.entries()[start_rows_[static_cast<std::size_t>(first + k)]];
            const float ry = list.y0 + static_cast<float>(k) * row_h;
            const game::ScreenBox row{px, ry, px + pw, ry + row_h - 4 * s};
            const bool on = e.tag == chosen_tag_;
            if (on) {
                renderer_->overlay_rect(row.x0, row.y0, pw, row.y1 - row.y0, kSelected);
                renderer_->overlay_rect(row.x0, row.y0, 3 * s, row.y1 - row.y0, kGoldBright);
            }
            const auto sym = state_symbols_.find(e.tag);
            if (sym != state_symbols_.end()) draw_symbol_box(sym->second, row.x0 + 8 * s, ry + 6 * s, 30 * s, 30 * s, 1.0f, kInkFaint, false);
            std::string name = e.name;
            while (name.size() > 6 && ui_width(name, 16 * s) > pw - 60 * s) name = name.substr(0, name.size() - 4) + "…";
            ui_text(name, row.x0 + 48 * s, ry + 19 * s, 16 * s, on ? kGoldBright : (e.playable ? kInk : kInkDim));
            const std::string sub = e.playable ? (e.capital.empty() ? "capitale non documentata" : e.capital) + " · " + std::to_string(e.provinces) + " province"
                                               : "senza territorio: non avviabile";
            ui_text(sub, row.x0 + 48 * s, ry + 37 * s, 13 * s, e.playable ? kInkFaint : kWarnS);
            menu_hits_.push_back({row, [this, tag = e.tag] { start_select_nation(tag, true); }});
        }
    } else {
        if (saves_.empty()) {
            for (const std::string& line : wrap("Nessuna partita salvata in " + saves_dir_.generic_string() + ". Durante una partita: F5 salva, il salvataggio automatico si regola nelle Opzioni.", pw, 15 * s)) {
                y += 21 * s;
                ui_text(line, px, y, 15 * s, kInkDim);
            }
        }
        for (std::size_t i = 0; i < saves_.size() && y < l.left.y1 - 80 * s; ++i) {
            const sim::SaveInfo& sv = saves_[i];
            const game::ScreenBox row{px, y, px + pw, y + 70 * s};
            const bool on = static_cast<int>(i) == start_save_;
            renderer_->overlay_rect(row.x0, row.y0, pw, row.y1 - row.y0, on ? kSelected : kPanelSoft);
            if (on) renderer_->overlay_rect(row.x0, row.y0, 3 * s, row.y1 - row.y0, kGoldBright);
            ui_text(sv.path.stem().string(), row.x0 + 12 * s, row.y0 + 22 * s, 16 * s, sv.loadable ? kInk : kInkDim);
            const std::string who = sv.meta.player_name.empty() ? (sv.meta.player.empty() ? std::string("osservatore") : sv.meta.player) : sv.meta.player_name;
            ui_text(who + " · " + sv.meta.game_date + " · " + sv.meta.scenario, row.x0 + 12 * s, row.y0 + 42 * s, 13 * s, kInkDim);
            ui_text(sv.loadable ? "salvato " + sv.meta.saved_at.substr(0, 16) + " · " + sv.meta.label : "non caricabile: " + sv.problem, row.x0 + 12 * s,
                    row.y0 + 60 * s, 12 * s, sv.loadable ? kInkFaint : kWarnS);
            menu_hits_.push_back({row, [this, i] { start_save_ = static_cast<int>(i); }});
            y += 78 * s;
        }
    }

    // 4. Right panel: the selected nation, from its data only.
    panel(l.right);
    const world::Nation* n = campaign_ ? campaign_->nation(chosen_tag_) : nullptr;
    const game::NationEntry* entry = start_catalog_.find(chosen_tag_);
    const float rx = l.right.x0 + 20 * s, rw = l.right.x1 - l.right.x0 - 40 * s;
    float ry = l.right.y0 + 20 * s;
    if (start_save_ >= 0 && start_save_ < static_cast<int>(saves_.size())) {
        const sim::SaveInfo& sv = saves_[static_cast<std::size_t>(start_save_)];
        ui_text("Partita salvata", rx, ry + 22 * s, 24 * s, kGoldBright, true);
        ry += 50 * s;
        for (const auto& [k, v] : std::vector<std::pair<std::string, std::string>>{{"Stato", sv.meta.player_name.empty() ? sv.meta.player : sv.meta.player_name},
                                                                                {"Data della campagna", sv.meta.game_date},
                                                                                {"Scenario", sv.meta.scenario},
                                                                                {"Salvata il", sv.meta.saved_at},
                                                                                {"Tipo", sv.meta.label}}) {
            ui_text(k, rx, ry + 14 * s, 13 * s, kInkFaint);
            ui_text(v.empty() ? "—" : v, rx + 150 * s, ry + 14 * s, 15 * s, kInk);
            ry += 26 * s;
        }
        if (!sv.loadable) ui_text("Non caricabile: " + sv.problem, rx, ry + 20 * s, 14 * s, kWarnS);
    } else if (!n || !entry) {
        for (const std::string& line : wrap("Scegli uno Stato cliccando sulla mappa, nell'elenco «Nazioni» o tra i consigliati qui sotto.", rw, 16 * s)) {
            ry += 24 * s;
            ui_text(line, rx, ry, 16 * s, kInkDim);
        }
    } else {
        const auto sym = state_symbols_.find(n->tag);
        const game::CardSymbol symbol = sym != state_symbols_.end() ? sym->second : game::CardSymbol{};
        draw_symbol_box(symbol, rx, ry, 112 * s, 112 * s, 1.0f, kInkDim, true);
        const float hx = rx + 128 * s, hw = rw - 128 * s;
        float hy = ry;
        for (const std::string& line : wrap(n->name, hw, 25 * s)) {
            hy += 28 * s;
            ui_text(line, hx, hy, 25 * s, kGoldBright);
        }
        hy += 22 * s;
        ui_text(game::entity_type_label(n->entity_type), hx, hy, 15 * s, kInk);
        renderer_->overlay_rect(hx, hy + 10 * s, 36 * s, 8 * s, render::Rgba{n->color[0], n->color[1], n->color[2], 255});
        ui_text("colore politico", hx + 44 * s, hy + 19 * s, 12 * s, kInkFaint);
        for (const std::string& line : wrap(symbol.caption + " · " + symbol.status, hw, 13 * s)) {
            hy += 18 * s;
            ui_text(line, hx, hy + 18 * s, 13 * s, symbol.present ? kInkDim : kWarnS);
        }
        ry = std::max(ry + 124 * s, hy + 34 * s);
        renderer_->overlay_rect(rx, ry, rw, 1 * s, kRule);
        ry += 8 * s;
        auto fact = [&](const std::string& label, const std::string& value, bool missing = false) {
            if (ry > l.right.y1 - 40 * s) return;
            ui_text(label, rx, ry + 16 * s, 13 * s, kInkFaint);
            float fy = ry;
            for (const std::string& line : wrap(missing ? "non documentato" : value, rw - 150 * s, 15 * s)) {
                ui_text(line, rx + 150 * s, fy + 16 * s, 15 * s, missing ? kInkFaint : kInk);
                fy += 20 * s;
            }
            ry = std::max(ry + 24 * s, fy + 4 * s);
        };
        fact("Capitale", n->capital_name, n->capital_name.empty());
        const std::string ruler = n->head.name.empty() ? n->ruler : n->head.name + (n->head.title.empty() ? "" : ", " + n->head.title);
        fact("Capo politico", ruler, ruler.empty());
        if (!n->head.reign_start.empty()) fact("In carica dal", n->head.reign_start + (n->head.reign_end.empty() ? "" : " al " + n->head.reign_end));
        fact("Governo", n->government, n->government.empty());
        fact("Data dello scenario", start_preview_ ? start_preview_->start_date : std::string{});
        fact("Province", std::to_string(entry->provinces));
        if (!n->religions.empty()) fact("Religione", n->religions.front());
        if (!n->cultures.empty()) fact("Cultura", n->cultures.front());
        const std::string certainty = n->confidence == "high" ? "alta" : n->confidence == "medium" ? "media" : n->confidence == "low" ? "bassa" : n->confidence;
        fact("Dati", (n->status == "draft" ? std::string("bozza") : n->status) + (certainty.empty() ? "" : ", certezza " + certainty));
        if (!n->notes.empty()) fact("Nota del dataset", n->notes);
        if (!entry->playable) {
            ry += 6 * s;
            for (const std::string& line : wrap("Non avviabile: " + entry->blocked_reason + ".", rw, 15 * s)) {
                ry += 20 * s;
                ui_text(line, rx, ry, 15 * s, kWarnS);
            }
        }
    }

    // 5. Bottom: recommended nations (a stated criterion), commands.
    panel(l.bottom);
    {
        const float bx = l.bottom.x0 + 16 * s;
        ui_text("Consigliati", bx, l.bottom.y0 + 24 * s, 15 * s, kGoldS, true);
        ui_text("con almeno " + std::to_string(start_rules_ ? start_rules_->min_provinces : 0) + " province e un simbolo documentato (data/rules/start_screen.json)", bx + 110 * s,
                l.bottom.y0 + 24 * s, 12 * s, kInkFaint);
        float cx = bx;
        const float cy = l.bottom.y0 + 38 * s, cs = 64 * s;
        const float limit = l.bottom.x1 - 520 * s;
        for (const std::string& tag : start_recommended_) {
            if (cx + cs > limit) break;
            const game::ScreenBox b{cx, cy, cx + cs, cy + cs + 30 * s};
            const bool on = tag == chosen_tag_;
            renderer_->overlay_rect(b.x0, b.y0, cs, b.y1 - b.y0, on ? kSelected : kPanelSoft);
            if (on) renderer_->overlay_rect(b.x0, b.y1 - 2.5f * s, cs, 2.5f * s, kGoldBright);
            if (const auto sym = state_symbols_.find(tag); sym != state_symbols_.end())
                draw_symbol_box(sym->second, b.x0 + 10 * s, b.y0 + 6 * s, cs - 20 * s, cs - 18 * s, 1.0f, kInkFaint, false);
            std::string label = tag;
            if (const game::NationEntry* e = start_catalog_.find(tag)) label = e->tag;
            ui_text(label, b.x0 + (cs - ui_width(label, 13 * s)) * 0.5f, b.y1 - 9 * s, 13 * s, on ? kGoldBright : kInkDim);
            menu_hits_.push_back({b, [this, tag] { start_select_nation(tag, true); }});
            cx += cs + 8 * s;
        }
        if (start_recommended_.empty()) ui_text("Nessuna nazione soddisfa il criterio in questo scenario.", bx, cy + 30 * s, 14 * s, kInkDim);
        // Commands, right to left.
        const float by1 = l.bottom.y1 - 16 * s, by0 = by1 - 50 * s;
        float x = l.bottom.x1 - 16 * s;
        const game::NationEntry* chosen = start_catalog_.find(chosen_tag_);
        const bool save_mode = start_save_ >= 0 && start_save_ < static_cast<int>(saves_.size());
        const bool can_play = save_mode ? saves_[static_cast<std::size_t>(start_save_)].loadable : (chosen && chosen->playable);
        const game::ScreenBox play{x - 190 * s, by0, x, by1};
        button(play, save_mode ? "Carica" : "Gioca", can_play, true, [this] { start_play(); });
        x = play.x0 - 10 * s;
        const game::ScreenBox back{x - 120 * s, by0 + 8 * s, x, by1};
        button(back, "Indietro", true, false, [this] { close_start_screen(); });
        x = back.x0 - 8 * s;
        const game::ScreenBox random{x - 160 * s, by0 + 8 * s, x, by1};
        button(random, "Nazione casuale", start_catalog_.playable_count() > 0, false, [this] {
            start_select_nation(game::random_nation(start_catalog_, start_random_seed_++), true);
        });
        // Why "Gioca" is off, or what went wrong.
        std::string why = start_notice_;
        if (why.empty() && !can_play)
            why = save_mode ? "Salvataggio non caricabile." : chosen ? chosen->name + ": " + chosen->blocked_reason : "Scegli una nazione per iniziare.";
        if (!why.empty()) {
            const auto lines = wrap(why, play.x1 - random.x0, 13 * s);
            float wy = by0 - 10 * s - 17 * s * static_cast<float>(lines.size() - 1);
            for (const std::string& line : lines) {
                ui_text(line, random.x0, wy, 13 * s, kWarnS);
                wy += 17 * s;
            }
        }
    }

    // 6. Tooltip of the province under the cursor (only over the map).
    if (start_hover_.province && !start_tooltip_.empty()) {
        float tw = 0;
        for (const std::string& line : start_tooltip_) tw = std::max(tw, ui_width(line, 14 * s));
        const float th = 12 * s + 20 * s * static_cast<float>(start_tooltip_.size());
        float tx = start_mouse_x_ + 18 * s, ty = start_mouse_y_ + 18 * s;
        if (tx + tw + 24 * s > static_cast<float>(w)) tx = start_mouse_x_ - tw - 36 * s;
        if (ty + th > static_cast<float>(h)) ty = start_mouse_y_ - th - 10 * s;
        renderer_->overlay_rect(tx, ty, tw + 24 * s, th, render::Rgba{12, 10, 8, 240});
        renderer_->overlay_rect(tx, ty, tw + 24 * s, 1.2f * s, kGoldS);
        float ly = ty + 20 * s;
        for (std::size_t i = 0; i < start_tooltip_.size(); ++i) {
            ui_text(start_tooltip_[i], tx + 12 * s, ly, 14 * s, i == 0 ? kGoldBright : kInk);
            ly += 20 * s;
        }
    }
    renderer_->end_overlay();
}

// The tooltip of a province: its name, its holder, an occupier if any, from the scenario data.
void Application::start_update_tooltip() {
    start_tooltip_.clear();
    if (!start_hover_.province || !campaign_) return;
    const world::ProvinceRecord& p = world_->provinces[*start_hover_.province];
    start_tooltip_.push_back(p.name);
    const world::ProvinceState* ps = campaign_->state(p.id);
    const world::Nation* owner = ps && !ps->owner.empty() ? campaign_->nation(ps->owner) : nullptr;
    start_tooltip_.push_back(owner ? "Stato: " + owner->name : std::string("nessuno Stato: territorio senza titolare nel 1444"));
    if (owner && owner->capital == p.id) start_tooltip_.push_back("capitale dello Stato");
    if (ps && !ps->controller.empty() && ps->controller != ps->owner)
        if (const world::Nation* c = campaign_->nation(ps->controller)) start_tooltip_.push_back("controllata da " + c->name);
}

// --- input -----------------------------------------------------------------------------------

bool Application::start_handle(const SDL_Event& event) {
    const StartLayout l = start_layout();
    const float ps = pixel_scale_;
    auto on_panels = [&](float x, float y) { return inside(l.top, x, y) || inside(l.left, x, y) || inside(l.right, x, y) || inside(l.bottom, x, y); };
    switch (event.type) {
        case SDL_EVENT_TEXT_INPUT:
            if (start_tab_ == 1 && start_search_focus_) {
                start_filter_.query += event.text.text;
                start_refilter();
            }
            return true;
        case SDL_EVENT_KEY_DOWN:
            if (event.key.key == SDLK_ESCAPE) {
                if (start_search_focus_) start_search_focus_ = false;
                else close_start_screen();
            } else if (event.key.key == SDLK_BACKSPACE && start_tab_ == 1 && start_search_focus_) {
                std::string& q = start_filter_.query;
                while (!q.empty() && (static_cast<unsigned char>(q.back()) & 0xC0) == 0x80) q.pop_back();  // a whole UTF-8 letter
                if (!q.empty()) q.pop_back();
                start_refilter();
            } else if (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER) {
                if (start_search_focus_ && !start_rows_.empty()) start_select_nation(start_catalog_.entries()[start_rows_.front()].tag, true);
                else start_play();
            } else if (event.key.key == SDLK_H && !start_search_focus_) {
                camera_->fit_world();
            }
            return true;
        case SDL_EVENT_MOUSE_WHEEL: {
            const float x = event.wheel.mouse_x * ps, y = event.wheel.mouse_y * ps;
            if (inside(start_list_box_, x, y) && start_tab_ == 1) {
                start_scroll_ = std::max(0.0f, start_scroll_ - event.wheel.y * 3.0f);
            } else if (!on_panels(x, y) && event.wheel.y != 0.0f) {
                camera_->zoom_at(geo::Vec2{x, y}, std::pow(1.2, static_cast<double>(event.wheel.y)));
            }
            return true;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            const float x = event.button.x * ps, y = event.button.y * ps;
            // A press on a panel belongs to the panel: no map drag starts there.
            dragging_ = !on_panels(x, y);
            drag_moved_ = false;
            drag_start_x_ = event.button.x;
            drag_start_y_ = event.button.y;
            return true;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            const float x = event.button.x * ps, y = event.button.y * ps;
            const bool was_drag = drag_moved_;
            dragging_ = false;
            if (event.button.button != SDL_BUTTON_LEFT || was_drag) return true;
            if (on_panels(x, y)) {
                start_search_focus_ = false;
                for (const MenuHit& hit : menu_hits_)
                    if (inside(hit.box, x, y)) {
                        auto action = hit.action;  // the action may rebuild menu_hits_
                        action();
                        break;
                    }
                return true;
            }
            // On the map: the province, its holder in the scenario, that state.
            start_search_focus_ = false;
            const game::PickResult pick = query_->pick(to_lonlat(event.button.x, event.button.y));
            const game::StateSelection sel = game::select_state(campaign_, *world_, pick);
            if (sel.open && !sel.owner.empty()) {
                start_select_nation(sel.owner, false);
                state_.province = sel.province;  // the card follows the province clicked
                start_notice_.clear();
            } else if (pick.province) {
                start_notice_ = world_->provinces[*pick.province].name + ": territorio senza titolare nello scenario, non attribuito a nessuno Stato.";
            }
            return true;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            const float x = event.motion.x * ps, y = event.motion.y * ps;
            start_mouse_x_ = x;
            start_mouse_y_ = y;
            if (dragging_) {
                if (std::abs(event.motion.x - drag_start_x_) + std::abs(event.motion.y - drag_start_y_) > 4.0f) drag_moved_ = true;
                if (drag_moved_) camera_->pan_pixels(event.motion.xrel * ps, event.motion.yrel * ps);
            }
            if (on_panels(x, y)) {
                start_hover_ = {};
            } else {
                start_hover_ = query_->pick(to_lonlat(event.motion.x, event.motion.y));
            }
            start_update_tooltip();
            return true;
        }
        default: return false;
    }
}

}  // namespace aeternum::app

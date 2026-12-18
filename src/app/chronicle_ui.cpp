// ED-3.7 (docs/reports/ED_3_7_CHRONICLE_REPORT.md): the world chronicle on the components of src/ui. A wide surface in
// the left column: the filters (category, importance, provenance, text, a state, a province, a war, a treaty, an
// episode), the period and its navigation, a page of events (oldest or newest first) and the event read, with its links;
// and the political map at the date of an event, rebuilt from the territorial chronology (sim::past_map). It reads the
// chronicle only: nothing here changes the simulation.

#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>

#include "app/application.hpp"
#include "sim/chronicle.hpp"
#include "sim/date.hpp"
#include "sim/statehood.hpp"
#include "ui/components.hpp"

namespace aeternum::app {

namespace {

constexpr std::size_t kPage = 40;
const char* const kImportance[] = {"Ogni importanza", "Da normale", "Da importante", "Da maggiore", "Solo epocali"};
const char* const kProvenance[] = {"", "scenario", "simulation", "player", "migration", "developer", "derived"};
const char* const kProvenanceLabel[] = {"Ogni provenienza", "Dallo scenario", "Dalla simulazione", "Dal giocatore", "Da migrazione", "Da sviluppo", "Derivati"};
const char* const kSpanLabel[] = {"Tutta la storia", "10 anni", "25 anni", "50 anni", "100 anni"};
constexpr int kSpanYears[] = {0, 10, 25, 50, 100};

std::string date_it(int day) { return sim::format_it(sim::from_serial(day)); }

// Buttons placed in a row that wraps: the rect of the next one of width `w`.
struct Flow {
    float x0, w, x, y, h, gap;
    ui::Rect next(float bw) {
        bw = std::min(bw, w);
        if (x > x0 && x + bw > x0 + w) {
            x = x0;
            y += h + gap;
        }
        const ui::Rect r{x, y, bw, h};
        x += bw + gap;
        return r;
    }
    [[nodiscard]] float bottom() const { return y + h; }
};

}  // namespace

void Application::open_chronicle(const std::string& state, const std::string& province, std::uint64_t war, std::uint64_t treaty) {
    if (!sim_) return;
    ChronicleView fresh;
    fresh.span = chronicle_.span;
    fresh.state = state;
    fresh.province = province;
    fresh.war = war;
    fresh.treaty = treaty;
    // A state or a province: its whole history, the most recent first; the world: the same.
    chronicle_ = fresh;
    chronicle_.period_year = sim_->state().date().year;
    chronicle_open_ = true;
    journal_open_ = false;  // the left side holds one thing at a time
    if (ui_) ui_->state("chronicle.list").scroll = 0;
}

void Application::show_past_map(int day) {
    if (!sim_ || !campaign_) return;
    const sim::GameState& s = sim_->state();
    const sim::PastMap pm = sim::past_map(s, day);
    world::Campaign past = *campaign_;
    for (const auto& [p, owner] : pm.owner)
        if (auto it = past.provinces.find(p); it != past.provinces.end()) it->second.owner = owner;
    for (const auto& [p, controller] : pm.controller)
        if (auto it = past.provinces.find(p); it != past.provinces.end()) it->second.controller = controller;
    past_campaign_ = std::move(past);
    past_day_ = day;
    past_note_ = pm.complete ? std::string("ricostruzione completa dalla cronologia territoriale") : "ricostruzione parziale: " + pm.note;
    if (mode_ != render::MapMode::Political) mode_ = render::MapMode::Political;
    apply_mode(mode_);
    std::cout << "chronicle: map at " << sim::format_iso(sim::from_serial(day)) << " (" << pm.owner.size() << " owners, " << pm.controller.size() << " controllers differ; "
              << (pm.complete ? "complete" : "partial") << ")\n";
}

void Application::close_past_map() {
    if (!past_campaign_) return;
    past_campaign_.reset();
    past_note_.clear();
    apply_mode(mode_);
}

void Application::draw_past_map_banner(float top) {
    if (!past_campaign_ || !ui_) return;
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const ui::Layer was = c.layer();
    c.set_layer(ui::Layer::Panel);
    const float sm = t.size("font.sm"), pad = t.size("space.3"), bh = t.size("control.compact");
    const std::string title = "Mappa storica · " + date_it(past_day_);
    const std::string back = "Torna al presente";
    // ED-3.7B.5: what the map shows of that day and what stays of today, one line each.
    static const std::string past = "Del passato: titolari e controllo delle province";
    static const std::string today = "Di oggi: nomi sulla mappa, eserciti, pannelli";
    const std::string lines[] = {past_note_, past, today};
    float tw = c.text_width(ui::Face::Historic, t.size("font.lg"), title);
    for (const std::string& l : lines) tw = std::max(tw, c.text_width(ui::Face::Ui, sm, l));
    const float bw = c.text_width(ui::Face::UiBold, sm, back) + 2 * pad;
    const ui::Rect vp = c.viewport();
    // Over the map, never over the chronicle: to the right of its panel when it is open.
    const float left = chronicle_open_ && chronicle_box_.x1 > chronicle_box_.x0 ? chronicle_box_.x1 / c.scale() + pad : 0.0f;
    const float room = vp.w - left;
    const float w = std::min(room - 2 * pad, tw + bw + 4 * pad + 3);
    const float lh = c.line_height(ui::Face::Historic, t.size("font.lg"), "title"), nh = c.line_height(ui::Face::Ui, sm);
    const ui::Rect box{left + (room - w) * 0.5f, top + t.size("space.2"), w, lh + 3 * nh + 2 * pad - t.size("space.1")};
    c.block("chronicle.past", box);
    c.fill(box, t.color("surface.primary"));
    c.fill(ui::Rect{box.x, box.y, 3, box.h}, t.color("accent.gold"));
    c.frame(box, 1, t.color("line.subtle"));
    const float tx = box.x + pad + 3, avail = box.w - bw - 3 * pad - 3;
    c.text(ui::Face::Historic, t.size("font.lg"), c.ellipsize(ui::Face::Historic, t.size("font.lg"), title, avail), tx,
           c.centred_baseline(ui::Face::Historic, t.size("font.lg"), box.y + pad * 0.6f, lh), t.color("text.gold"));
    for (int i = 0; i < 3; ++i)
        c.text(ui::Face::Ui, sm, c.ellipsize(ui::Face::Ui, sm, lines[i], avail), tx, c.centred_baseline(ui::Face::Ui, sm, box.y + pad * 0.6f + lh + static_cast<float>(i) * nh, nh), t.color("text.secondary"));
    ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Secondary);
    o.description = "Torna alla mappa politica di oggi (Esc).";
    o.command = "game.back";
    if (ui::button(c, "chronicle.past.back", back, ui::Rect{box.x + box.w - bw - pad, box.y + (box.h - bh) * 0.5f, bw, bh}, o)) close_past_map();
    const float s = c.scale();
    panel_blockers_.push_back(game::ScreenBox{box.x * s, box.y * s, (box.x + box.w) * s, (box.y + box.h) * s});
    c.set_layer(was);
}

void Application::draw_chronicle_panel(const ui::Rect& r) {
    if (!sim_) return;
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const sim::GameState& s = sim_->state();
    const sim::ChronicleState& ch = s.chronicle;
    ChronicleView& v = chronicle_;
    const std::vector<std::string>& cats = sim::chronicle_categories();
    const int first_year = sim::from_serial(s.start_day).year, last_year = s.date().year;
    const int span = kSpanYears[std::clamp(v.span, 0, 4)];
    if (span > 0) v.period_year = std::clamp(v.period_year, first_year, last_year);

    // The query of the view, and its page (made again only when something it reads changed).
    sim::ChronicleQuery q;
    if (v.category > 0 && v.category <= static_cast<int>(cats.size())) q.categories = {cats[static_cast<std::size_t>(v.category - 1)]};
    q.min_importance = v.importance == 0 ? 0 : v.importance + 1;
    q.provenance = kProvenance[std::clamp(v.provenance, 0, 6)];
    q.state = v.state;
    q.province = v.province;
    q.war = v.war;
    q.treaty = v.treaty;
    q.episode = v.episode;
    q.text = v.text;
    q.newest_first = v.newest_first;
    if (span > 0) {
        q.from = sim::to_serial(sim::Date{v.period_year, 1, 1});
        q.to = sim::to_serial(sim::Date{v.period_year + span, 1, 1}) - 1;
    }
    const std::string key = std::to_string(v.category) + "|" + std::to_string(q.min_importance) + "|" + q.provenance + "|" + q.state + "|" + q.province + "|" +
                            std::to_string(q.war) + "|" + std::to_string(q.treaty) + "|" + std::to_string(q.episode) + "|" + q.text + "|" + std::to_string(q.from) + "|" +
                            std::to_string(q.to) + "|" + (q.newest_first ? "n" : "o") + "|" + std::to_string(v.page) + "|" + std::to_string(ch.events.size());
    if (key != v.key) {
        sim::ChroniclePage page = sim::query_chronicle(s, q, v.page * kPage, kPage);
        if (page.events.empty() && v.page > 0 && page.total > 0) {  // the filters shrank the list under the page in view
            v.page = (page.total - 1) / kPage;
            page = sim::query_chronicle(s, q, v.page * kPage, kPage);
        }
        v.ids.clear();
        for (const sim::ChronicleEvent* e : page.events) v.ids.push_back(e->id);
        v.total = page.total;
        v.key = key;
        // The event read stays only while it is in the list made by the filters; otherwise the first of the page.
        if (!v.ids.empty() && std::find(v.ids.begin(), v.ids.end(), v.selected) == v.ids.end()) v.selected = v.ids.front();
    }

    // The surface: title, what the chronicle holds, close.
    ui::Rect inner = ui::panel(c, "chronicle", r);
    const float title_size = t.size("font.xl"), title_h = c.line_height(ui::Face::Historic, title_size, "title");
    const float bh = t.size("control.compact"), gap = t.size("space.2"), sm = t.size("font.sm"), xs = t.size("font.xs");
    const float lh = c.line_height(ui::Face::Ui, sm), xh = c.line_height(ui::Face::Ui, xs);
    {
        const ui::Rect band = ui::take_top(inner, title_h, t.size("space.1"));
        c.text(ui::Face::Historic, title_size, "Cronologia del mondo", band.x, c.centred_baseline(ui::Face::Historic, title_size, band.y, title_h), t.color("text.gold"));
        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        o.command = "ui.chronicle";
        o.description = "Chiude la cronologia (L o Esc).";
        if (ui::icon_button(c, "chronicle.close", "action.close", ui::Rect{band.x + band.w - bh, band.y + (title_h - bh) * 0.5f, bh, bh}, o)) {
            chronicle_open_ = false;
            return;
        }
        std::string sub = std::to_string(ch.events.size()) + " eventi registrati dal " + date_it(s.start_day);
        if (ch.migrated_from != 0) sub += " · ricostruita da un salvataggio di formato " + std::to_string(ch.migrated_from);
        if (!ch.gaps.empty()) sub += " · " + std::to_string(ch.gaps.size()) + (ch.gaps.size() == 1 ? " lacuna dichiarata" : " lacune dichiarate");
        const ui::Rect line = ui::take_top(inner, lh, gap);
        c.text(ui::Face::Ui, sm, c.ellipsize(ui::Face::Ui, sm, sub, line.w), line.x, c.centred_baseline(ui::Face::Ui, sm, line.y, lh), t.color("text.secondary"));
        c.fill(ui::Rect{inner.x, inner.y - t.size("space.1"), inner.w, 1}, t.color("line.subtle"));
    }
    if (!ch.built) {
        c.text(ui::Face::Ui, sm, "La cronologia non è attiva in questa partita (regole della simulazione non caricate).", inner.x,
               c.centred_baseline(ui::Face::Ui, sm, inner.y, lh), t.color("text.secondary"));
        return;
    }
    const auto reset_page = [&] {
        v.page = 0;
        if (ui_) ui_->state("chronicle.list").scroll = 0;
    };

    // Categories.
    {
        const ui::Rect bar = ui::take_top(inner, bh, gap);
        std::vector<std::string> labels{"Tutte"};
        for (const std::string& k : cats) labels.push_back(sim::chronicle_category_name(k));
        const ui::TabBarResult tr = ui::tab_bar(c, "chronicle.category", labels, v.category, bar, "Altre");
        if (tr.clicked >= 0 && tr.clicked != v.category) {
            v.category = tr.clicked;
            reset_page();
        }
    }
    // Search, importance, provenance, order.
    {
        ui::Rect row = ui::take_top(inner, bh, gap);
        const float cw = std::clamp(row.w * 0.25f, 190.0f, 250.0f);
        const ui::Rect order = ui::take_right(row, c.text_width(ui::Face::UiBold, sm, "Dal più recente") + 2 * t.size("space.3"), gap);
        const ui::Rect prov = ui::take_right(row, cw, gap);
        const ui::Rect imp = ui::take_right(row, cw, gap);
        ui::TextFieldOptions to;
        to.placeholder = "Cerca nei titoli e nei nomi";
        to.max_chars = 40;
        if (ui::text_field(c, "chronicle.search", row, v.text, to).changed) reset_page();
        std::vector<std::string> imps(std::begin(kImportance), std::end(kImportance));
        if (ui::choice(c, "chronicle.importance", imp, imps, v.importance)) reset_page();
        std::vector<std::string> provs(std::begin(kProvenanceLabel), std::end(kProvenanceLabel));
        if (ui::choice(c, "chronicle.provenance", prov, provs, v.provenance)) reset_page();
        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        o.description = "L'ordine dell'elenco.";
        if (ui::button(c, "chronicle.order", v.newest_first ? "Dal più recente" : "Dal più antico", order, o)) {
            v.newest_first = !v.newest_first;
            reset_page();
        }
    }
    // The period and the navigation in time.
    {
        ui::Rect row = ui::take_top(inner, bh, gap);
        std::vector<std::string> spans(std::begin(kSpanLabel), std::end(kSpanLabel));
        const ui::Rect pick = ui::take_left(row, std::clamp(row.w * 0.2f, 180.0f, 200.0f), gap);
        if (ui::choice(c, "chronicle.span", pick, spans, v.span)) {
            if (kSpanYears[v.span] > 0) v.period_year = std::max(first_year, last_year - (last_year - first_year) % kSpanYears[v.span]);
            reset_page();
        }
        Flow f{row.x, row.w, row.x, row.y, bh, t.size("space.1")};
        const auto nav = [&](const std::string& id, const std::string& label, bool enabled, const std::string& reason, const std::string& what, const char* icon = "") {
            ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
            o.enabled = enabled;
            o.reason = reason;
            o.description = what;
            o.icon = icon;
            const float iw = *icon ? t.size("icon.sm") + gap : 0.0f;
            return ui::button(c, id, label, f.next(c.text_width(ui::Face::UiBold, sm, label) + 2 * t.size("space.3") + iw), o);
        };
        const bool periods = span > 0;
        const std::string whole = "Scegli un periodo di 10, 25, 50 o 100 anni.";
        if (nav("chronicle.prev_period", "Periodo precedente", periods && v.period_year > first_year, periods ? "È il primo periodo della campagna." : whole, "Il periodo precedente.", "nav.previous")) {
            v.period_year = std::max(first_year, v.period_year - span);
            reset_page();
        }
        if (nav("chronicle.next_period", "Periodo successivo", periods && v.period_year + span <= last_year, periods ? "È il periodo di oggi." : whole, "Il periodo successivo.", "nav.next")) {
            v.period_year += span;
            reset_page();
        }
        if (nav("chronicle.start", "Inizio", true, "", "L'inizio della campagna: il primo periodo, dal più antico.")) {
            v.period_year = first_year;
            v.newest_first = false;
            reset_page();
        }
        if (nav("chronicle.today", "Oggi", true, "", "Oggi: il periodo in corso, dal più recente.")) {
            if (span > 0) v.period_year = std::max(first_year, last_year - (last_year - first_year) % span);
            v.newest_first = true;
            reset_page();
        }
        const std::string when = span > 0 ? std::to_string(v.period_year) + "–" + std::to_string(v.period_year + span - 1) : std::to_string(first_year) + "–" + std::to_string(last_year);
        const float ww = c.text_width(ui::Face::UiBold, sm, when);
        if (f.x + ww <= f.x0 + f.w)
            c.text(ui::Face::UiBold, sm, when, f.x + t.size("space.1"), c.centred_baseline(ui::Face::UiBold, sm, f.y, bh), t.color("text.primary"));
        if (f.bottom() > row.y + row.h) (void)ui::take_top(inner, f.bottom() - row.y - row.h, 0);
    }
    // The scope in force (a state, a province, a war, a treaty, an episode): each one with its button to remove it.
    {
        struct Scope {
            std::string id, label;
            std::function<void()> clear;
        };
        std::vector<Scope> scopes;
        const auto event_title = [&](std::uint64_t id) {
            const sim::ChronicleEvent* e = sim::chronicle_event(s, id);
            return e ? sim::chronicle_title(s, *e) : std::string("evento ") + std::to_string(id);
        };
        if (!v.state.empty()) {
            const world::Nation* n = s.campaign.nation(v.state);
            scopes.push_back({"state", "Stato: " + (n ? n->name : v.state), [&] { v.state.clear(); }});
        }
        if (!v.province.empty()) {
            const world::ProvinceRecord* p = world_ ? world_->province(v.province) : nullptr;
            scopes.push_back({"province", "Provincia: " + (p && !p->name.empty() ? p->name : v.province), [&] { v.province.clear(); }});
        }
        if (v.war) scopes.push_back({"war", "Guerra: " + event_title(v.war), [&] { v.war = 0; }});
        if (v.treaty) scopes.push_back({"treaty", "Trattato n. " + std::to_string(v.treaty), [&] { v.treaty = 0; }});
        if (v.episode) scopes.push_back({"episode", "Episodio: " + event_title(v.episode), [&] { v.episode = 0; }});
        if (!scopes.empty()) {
            Flow f{inner.x, inner.w, inner.x, inner.y, bh, t.size("space.1")};
            for (const Scope& sc : scopes) {
                ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Secondary);
                o.icon = "action.close";
                o.description = "Toglie questo filtro.";
                const std::string label = c.ellipsize(ui::Face::UiBold, sm, sc.label, std::min(inner.w * 0.5f, 320.0f));
                if (ui::button(c, "chronicle.scope." + sc.id, label, f.next(c.text_width(ui::Face::UiBold, sm, label) + 2 * t.size("space.3") + t.size("icon.sm") + 2 * gap), o)) {
                    sc.clear();
                    reset_page();
                }
            }
            (void)ui::take_top(inner, f.bottom() - inner.y, gap);
        }
    }

    // The list on the left, the event read on the right (under it when the surface is narrow).
    const bool side = inner.w >= 620;
    ui::Rect list = inner, detail{};
    if (side)
        detail = ui::take_right(list, std::floor(inner.w * 0.44f), t.size("space.3"));
    else
        detail = ui::take_bottom(list, std::floor(inner.h * 0.45f), t.size("space.3"));
    if (side) c.fill(ui::Rect{detail.x - t.size("space.3") * 0.5f, detail.y, 1, detail.h}, t.color("line.subtle"));

    // The page footer: pages and their navigation.
    {
        const ui::Rect foot = ui::take_bottom(list, bh, gap);
        const std::size_t pages = std::max<std::size_t>(1, (v.total + kPage - 1) / kPage);
        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        const float iw = t.size("icon.sm") + gap;
        o.icon = "nav.previous";
        const float pw = c.text_width(ui::Face::UiBold, sm, "Precedenti") + 2 * t.size("space.3") + iw;
        o.enabled = v.page > 0;
        o.reason = "È la prima pagina.";
        if (ui::button(c, "chronicle.page_prev", "Precedenti", ui::Rect{foot.x, foot.y, pw, bh}, o)) --v.page;
        o.enabled = v.page + 1 < pages;
        o.reason = "È l'ultima pagina.";
        o.icon = "nav.next";
        const float nw = c.text_width(ui::Face::UiBold, sm, "Successivi") + 2 * t.size("space.3") + iw;
        if (ui::button(c, "chronicle.page_next", "Successivi", ui::Rect{foot.x + foot.w - nw, foot.y, nw, bh}, o)) ++v.page;
        const std::string where = v.total == 0 ? std::string("nessun evento")
                                               : std::to_string(v.page * kPage + 1) + "–" + std::to_string(std::min(v.total, (v.page + 1) * kPage)) + " di " + std::to_string(v.total) +
                                                     " · pagina " + std::to_string(v.page + 1) + " di " + std::to_string(pages);
        const float ww = c.text_width(ui::Face::Ui, xs, where);
        c.text(ui::Face::Ui, xs, where, foot.x + (foot.w - ww) * 0.5f, c.centred_baseline(ui::Face::Ui, xs, foot.y, bh), t.color("text.secondary"));
    }

    // The rows: date, title; then category, importance, provenance in small type. Bold from "importante", a gold
    // mark from "maggiore": the importance is also written, never shown by the type alone.
    {
        const float pad = t.size("space.1"), rh = xh + lh + 2 * pad;
        const float content = std::max(1.0f, rh * static_cast<float>(v.ids.size()));
        const ui::Scroll scroll = ui::begin_scroll(c, "chronicle.list", list, content);
        const ui::Rect& view = scroll.view;
        if (v.ids.empty()) {
            const std::string none = ch.events.empty() ? "La cronologia è ancora vuota." : "Nessun evento con questi filtri in questo periodo.";
            c.text(ui::Face::Ui, sm, none, view.x, c.centred_baseline(ui::Face::Ui, sm, view.y, lh), t.color("text.secondary"));
        }
        float y = view.y - scroll.offset;
        for (std::size_t i = 0; i < v.ids.size(); ++i, y += rh) {
            const sim::ChronicleEvent* e = sim::chronicle_event(s, v.ids[i]);
            if (e == nullptr) continue;
            const std::string id = "chronicle.row." + std::to_string(i);
            const ui::Rect rr{view.x, y, view.w, rh};
            const ui::Interaction in = c.interact(id, rr, true, true);
            if (in.triggered()) v.selected = e->id;
            if (y + rh < view.y || y > view.y + view.h) continue;
            const bool chosen = e->id == v.selected;
            if (chosen) c.fill(rr, t.color("surface.raised"), t.size("radius.control"));
            else if (in.hovered) c.fill(rr, t.color("surface.sunken"), t.size("radius.control"));
            if (chosen) c.fill(ui::Rect{rr.x, rr.y + 3, 2, rr.h - 6}, t.color("accent.gold"));
            const float tx = rr.x + t.size("space.4") + 4;
            if (e->importance >= sim::kMajor) c.fill(ui::Rect{rr.x + 6, y + pad + xh + lh * 0.5f - 3, 6, 6}, t.color("text.gold"));
            const std::string meta = date_it(e->day) + " · " + sim::chronicle_category_name(e->category) + " · " + sim::chronicle_importance_name(e->importance);
            c.text(ui::Face::Ui, xs, c.ellipsize(ui::Face::Ui, xs, meta, rr.w - t.size("space.3")), tx, c.centred_baseline(ui::Face::Ui, xs, y + pad, xh), t.color("text.secondary"));
            const ui::Face face = e->importance >= sim::kImportant ? ui::Face::UiBold : ui::Face::Ui;
            c.text(face, sm, c.ellipsize(face, sm, sim::chronicle_title(s, *e), rr.w - t.size("space.3")), tx, c.centred_baseline(face, sm, y + pad + xh, lh),
                   t.color(e->importance >= sim::kImportant ? "text.primary" : "text.secondary"));
            ui::focus_ring(c, id, rr);
        }
        ui::end_scroll(c, scroll);
    }

    // The event read.
    // With nothing in the list, nothing is read (an event outside the filters would look like their result).
    const sim::ChronicleEvent* e = v.selected && !v.ids.empty() ? sim::chronicle_event(s, v.selected) : nullptr;
    if (e == nullptr) {
        c.text(ui::Face::Ui, sm, v.ids.empty() ? "Nessun evento da leggere." : "Scegli un evento dall'elenco.", detail.x, c.centred_baseline(ui::Face::Ui, sm, detail.y, lh), t.color("text.secondary"));
        return;
    }
    std::uint64_t go = 0;  // an event to read next
    std::string open_state;
    const auto lay = [&](const ui::Rect& area, float offset, bool draw) {
        float y = area.y - offset;
        const auto visible = [&](float y0, float h) { return draw && y0 + h >= area.y && y0 <= area.y + area.h; };
        const auto para = [&](ui::Face face, float size, const std::string& text, const char* colour, float after) {
            if (text.empty()) return;
            const float h = c.line_height(face, size, face == ui::Face::Historic ? "title" : "");
            for (const std::string& l : c.wrap(face, size, text, area.w)) {
                if (visible(y, h)) c.text(face, size, l, area.x, c.centred_baseline(face, size, y, h), t.color(colour));
                y += h;
            }
            y += after;
        };
        const auto heading = [&](const std::string& text) {
            const float h = c.line_height(ui::Face::UiBold, xs);
            if (visible(y, h)) {
                c.text(ui::Face::UiBold, xs, text, area.x, c.centred_baseline(ui::Face::UiBold, xs, y, h), t.color("text.gold"));
                c.fill(ui::Rect{area.x, y + h, area.w, 1}, t.color("line.subtle"));
            }
            y += h + t.size("space.1") + 1;
        };
        const auto fact = [&](const std::string& label, const std::string& value) {
            if (value.empty()) return;
            para(ui::Face::Ui, sm, label + ": " + value, "text.primary", 0);
        };
        const auto buttons = [&](const std::vector<std::pair<std::string, std::string>>& items, const std::string& prefix, const std::string& what,
                                 const std::function<void(std::size_t)>& run) {
            Flow f{area.x, area.w, area.x, y, bh, t.size("space.1")};
            for (std::size_t i = 0; i < items.size(); ++i) {
                const std::string label = c.ellipsize(ui::Face::UiBold, sm, items[i].second, area.w - 2 * t.size("space.3"));
                const ui::Rect br = f.next(c.text_width(ui::Face::UiBold, sm, label) + 2 * t.size("space.3"));
                if (!draw) continue;
                if (br.y + br.h < area.y || br.y > area.y + area.h) {
                    (void)c.interact(prefix + std::to_string(i), br, true, true);  // still in the Tab order
                    continue;
                }
                ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
                o.description = what;
                if (ui::button(c, prefix + std::to_string(i), label, br, o)) run(i);
            }
            if (!items.empty()) y = f.bottom() + gap;
        };

        para(ui::Face::Ui, xs, date_it(e->day) + " · " + sim::chronicle_category_name(e->category) + " · " + sim::chronicle_importance_name(e->importance), "text.secondary", 2);
        para(ui::Face::Historic, t.size("font.lg"), sim::chronicle_title(s, *e), "text.gold", gap);
        if (!e->cause.empty()) para(ui::Face::Ui, sm, "Causa: " + e->cause, "text.primary", t.size("space.1"));
        para(ui::Face::Ui, sm, e->detail, "text.secondary", gap);

        // The states involved, with their name of that day: their chronicle, their panel.
        std::vector<std::string> tags;
        if (!e->subject.empty()) tags.push_back(e->subject);
        for (const std::string& o : e->others)
            if (std::find(tags.begin(), tags.end(), o) == tags.end()) tags.push_back(o);
        if (!tags.empty()) {
            heading(tags.size() == 1 ? "Stato coinvolto" : "Stati coinvolti");
            std::vector<std::pair<std::string, std::string>> items;
            for (const std::string& tg : tags) items.push_back({tg, sim::chronicle_name(*e, tg)});
            buttons(items, "chronicle.state.", "Restringe la cronologia a questo Stato.", [&](std::size_t i) {
                const std::string tg = items[i].first;
                v.state = tg;
                v.selected = e->id;
                reset_page();
            });
            std::vector<std::pair<std::string, std::string>> panels;
            for (const std::string& tg : tags)
                if (s.campaign.nation(tg) != nullptr && sim::existence(s, tg) != "dissolved") panels.push_back({tg, "Pannello: " + s.campaign.nation(tg)->name});
            buttons(panels, "chronicle.panel.", "Apre il pannello dello Stato com'è oggi.", [&](std::size_t i) { open_state = panels[i].first; });
        }
        // The provinces: the chronicle of each, and the view on it.
        if (!e->provinces.empty()) {
            heading(e->provinces.size() == 1 ? "Provincia" : "Province (" + std::to_string(e->provinces.size()) + ")");
            std::vector<std::pair<std::string, std::string>> items;
            for (std::size_t i = 0; i < e->provinces.size() && i < 12; ++i) {
                const world::ProvinceRecord* p = world_ ? world_->province(e->provinces[i]) : nullptr;
                items.push_back({e->provinces[i], p && !p->name.empty() ? p->name : std::string("provincia senza nome")});
            }
            buttons(items, "chronicle.province.", "Restringe la cronologia a questa provincia e porta la vista su di essa.", [&](std::size_t i) {
                const std::string pid = items[i].first;
                v.province = pid;
                v.selected = e->id;
                reset_page();
                if (const world::ProvinceRecord* p = world_ ? world_->province(pid) : nullptr; p && projection_ && camera_) camera_->set_center(projection_->forward(p->label_point));
            });
            if (e->provinces.size() > 12) para(ui::Face::Ui, xs, "e altre " + std::to_string(e->provinces.size() - 12) + " province", "text.secondary", gap);
        }
        // The war, the treaty, the episode: their whole history.
        {
            std::vector<std::pair<std::string, std::string>> items;
            const std::uint64_t episode = e->episode != 0 ? e->episode : (ch.by_episode.count(e->id) ? e->id : 0);
            if (e->war) items.push_back({"war", "Storia della guerra"});
            if (e->treaty) items.push_back({"treaty", "Storia del trattato"});
            if (episode && episode != e->war) items.push_back({"episode", "Tutto l'episodio"});
            if (!items.empty()) heading("Storia collegata");
            buttons(items, "chronicle.scope_of.", "Restringe la cronologia a questa storia.", [&](std::size_t i) {
                if (items[i].first == "war") v.war = e->war;
                if (items[i].first == "treaty") v.treaty = e->treaty;
                if (items[i].first == "episode") v.episode = episode;
                v.selected = e->id;
                reset_page();
            });
        }
        // Linked events: those it names, and those that name it.
        {
            std::vector<std::uint64_t> links = e->related;
            if (e->episode && e->episode != e->id) links.insert(links.begin(), e->episode);
            if (const auto it = ch.by_related.find(e->id); it != ch.by_related.end())
                for (const std::uint32_t pos : it->second) links.push_back(ch.events[pos].id);
            std::sort(links.begin(), links.end());
            links.erase(std::unique(links.begin(), links.end()), links.end());
            links.erase(std::remove(links.begin(), links.end(), e->id), links.end());
            if (!links.empty()) {
                heading("Eventi collegati");
                std::vector<std::pair<std::string, std::string>> items;
                for (std::size_t i = 0; i < links.size() && i < 10; ++i)
                    if (const sim::ChronicleEvent* l = sim::chronicle_event(s, links[i]))
                        items.push_back({std::to_string(l->id), date_it(l->day) + " · " + sim::chronicle_title(s, *l)});
                buttons(items, "chronicle.link.", "Legge questo evento.", [&](std::size_t i) { go = std::strtoull(items[i].first.c_str(), nullptr, 10); });
            }
        }
        // Where it comes from.
        heading("Provenienza");
        fact("Origine", sim::chronicle_provenance_name(e->provenance));
        fact("Attendibilità", sim::chronicle_reliability_name(e->reliability));
        fact("Fonte del dato", e->reference);
        y += gap;
        // Previous and next in time, and the map of that day.
        {
            std::vector<std::pair<std::string, std::string>> items;
            items.push_back({"prev", "Evento precedente"});
            items.push_back({"next", "Evento successivo"});
            items.push_back({"map", "Mappa a questa data"});
            if (e->source == "territorial") items.push_back({"before", "Mappa il giorno prima"});
            buttons(items, "chronicle.nav.", "Scorre la cronologia o mostra la mappa politica di quel giorno.", [&](std::size_t i) {
                if (items[i].first == "prev" && e->id > 1) go = e->id - 1;
                if (items[i].first == "next" && e->id < ch.events.size()) go = e->id + 1;
                if (items[i].first == "map") show_past_map(e->day);
                if (items[i].first == "before") show_past_map(e->day - 1);
            });
        }
        return y + offset - area.y;
    };
    const float content = lay(ui::Rect{detail.x, detail.y, ui::scroll_view_width(detail.w), detail.h}, 0.0f, false);
    const ui::Scroll scroll = ui::begin_scroll(c, "chronicle.detail", detail, content);
    lay(scroll.view, scroll.offset, true);
    ui::end_scroll(c, scroll);
    if (go != 0) {
        v.selected = go;
        ui_->state("chronicle.detail").scroll = 0;
    }
    if (!open_state.empty()) open_nation_panel(open_state, "Panoramica");
}

}  // namespace aeternum::app

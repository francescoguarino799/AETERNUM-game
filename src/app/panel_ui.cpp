// The national panel (docs/interface.md): hidden until a state or a province is
// selected, it slides in from the right over the map. Header with the state's
// symbol and a map of its territory, tabs, and a scrolling page. The content is
// game::build_state_card and the tabs added to it (economy, war, province,
// symbol), rebuilt every frame from the campaign; this file only lays it out.
#include <algorithm>
#include <cctype>
#include <cmath>

#include "app/application.hpp"
#include "app/style.hpp"
#include "game/court_view.hpp"
#include "game/diplomacy_card.hpp"
#include "game/emblems.hpp"
#include "game/hud.hpp"
#include "game/politics_card.hpp"

namespace aeternum::app {

using namespace style;

namespace {

bool inside(const game::ScreenBox& b, float x, float y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }

// One thing drawn on the scrolling page, in page coordinates (before the scroll).
struct Op {
    enum Kind { Text, Rect, Symbol, Icon, Chart } kind = Text;
    float x = 0, y = 0, w = 0, h = 0;  // y: top; h: the line or the box
    std::string text;
    float size = 0;
    render::Rgba color{0, 0, 0, 255};
    bool caps = false;
    game::CardSymbol symbol;
    int icon = 0;
};

}  // namespace

void Application::draw_state_card(float /*top*/) {
    card_drawn_ = false;
    card_tab_boxes_.clear();
    card_action_boxes_.clear();
    card_relation_boxes_.clear();
    card_tab_title_.clear();
    if (state_.open) card_shown_ = state_;
    if (!campaign_ || !world_ || !card_shown_.province || !panel_slide_.visible()) return;
    const game::StateSelection sel = card_shown_;
    game::StateCard card = game::build_state_card(*campaign_, *world_, political_.get(), sel);
    if (card.title.empty()) return;
    const heraldry::Registry* registry = heraldry_ ? &*heraldry_ : nullptr;
    if (card.is_state) {
        game::add_symbol_section(card, registry);
        if (sim_ && economy_rules_) {
            const std::string province = world_->provinces[*sel.province].id;
            game::add_economy_tab(card, sim_->state(), *economy_rules_, sim_->state().player, province, military_rules_ ? &*military_rules_ : nullptr,
                                  goods_rules_ ? &*goods_rules_ : nullptr, merchant_rules_ ? &*merchant_rules_ : nullptr, trade_rules_ ? &*trade_rules_ : nullptr);
            if (military_rules_) game::add_war_tab(card, sim_->state(), *military_rules_, sim_->state().player, diplomacy_rules_ ? &*diplomacy_rules_ : nullptr);
            if (diplomacy_rules_) game::add_diplomacy_tab(card, sim_->state(), *diplomacy_rules_, movement_graph_.get(), sim_->state().player);
            if (policy_rules_ && merchant_rules_)
                game::add_trade_policy_tab(card, sim_->state(), *policy_rules_, goods_rules_ ? &*goods_rules_ : nullptr, sim_->state().player, province);
        }
        game::add_province_tab(card, *campaign_, *world_, *sel.province, sim_ ? &sim_->state() : nullptr, military_rules_ ? &*military_rules_ : nullptr);
        // A thematic map adds what it shows of this province at the top of its tab (docs/cartography.md).
        if (thematic_) {
            const game::ThemeContext ctx{*world_, campaign_, sim_ ? &sim_->state() : nullptr, economy_rules_ ? &*economy_rules_ : nullptr};
            for (game::CardTab& t : card.tabs)
                if (t.title == "Provincia")
                    t.sections.insert(t.sections.begin(), game::CardSection{std::string("Mappa: ") + game::theme_name(thematic_->theme),
                                                                           game::theme_rows(thematic_->theme, ctx, *sel.province)});
            if (thematic_->theme == game::Theme::Evolution && sim_)
                game::add_evolution_section(card, sim_->state(), *campaign_, world_->provinces[*sel.province].id, history_range_);
        }
        if (sim_ && dynasty_rules_) game::add_court_tab(card, game::court_view(sim_->state(), *dynasty_rules_, card.tag));
        if (sim_ && politics_rules_) game::add_politics_tab(card, sim_->state(), *politics_rules_, sim_->state().player, politics_focus_);
    }
    game::order_tabs(card);
    std::vector<std::string> titles;
    if (card.is_state) titles.emplace_back("Panoramica");
    for (const game::CardTab& t : card.tabs) titles.push_back(t.title);
    if (titles.empty()) return;
    if (!card_tab_request_.empty()) {
        int found = 0;
        for (std::size_t i = 0; i < titles.size(); ++i)
            if (titles[i] == card_tab_request_) found = static_cast<int>(i);
        state_.tab = card_shown_.tab = found;
        card_tab_request_.clear();
        card_scroll_ = 0;
    }
    const int tab = std::clamp(card_shown_.tab, 0, static_cast<int>(titles.size()) - 1);
    card_tab_title_ = titles[static_cast<std::size_t>(tab)];
    const bool overview = card.is_state && tab == 0;
    const game::CardTab* page = overview ? nullptr : &card.tabs[static_cast<std::size_t>(tab - (card.is_state ? 1 : 0))];

    const float s = hud_.scale;
    const game::ScreenBox P = hud_.panel;
    const float width = P.x1 - P.x0;
    const float x = P.x0 + (1.0f - panel_slide_.eased()) * (width + 30 * s);
    const float y = P.y0, bottom = P.y1, pad = 20 * s, inner = width - 2 * pad;

    auto wrap = [&](const std::string& text, float max_width, float size, bool caps = false) {
        std::vector<std::string> lines;
        std::string current;
        for (std::size_t pos = 0; pos <= text.size();) {
            std::size_t next = text.find(' ', pos);
            if (next == std::string::npos) next = text.size();
            const std::string word = text.substr(pos, next - pos);
            const std::string candidate = current.empty() ? word : current + " " + word;
            if (!current.empty() && ui_width(candidate, size, caps) > max_width) {
                lines.push_back(current);
                current = word;
            } else {
                current = candidate;
            }
            pos = next + 1;
        }
        if (!current.empty()) lines.push_back(current);
        return lines;
    };

    // --- frame and header ---------------------------------------------------------------------
    draw_ornate_frame({x, y, x + width, bottom}, kParchment, s);
    const float header_h = 150 * s;
    const float hx = x + 5 * s, hy = y + 5 * s, hw = width - 10 * s, hh = header_h - 5 * s;
    renderer_->overlay_rect(hx, hy, hw, hh, kParchmentDeep);
    // The state's territory, drawn from the map itself (refresh_offscreen_maps); the
    // name stands on the parchment that fades into it.
    if (card.is_state && card_map_texture_ != 0 && card_map_key_.rfind(card.tag + "/", 0) == 0)
        renderer_->overlay_image(card_map_texture_, hx, hy, hw, hh, 0.92f);
    renderer_->flush_overlay();  // images are drawn after shapes: the fade must come after the map
    const render::Rgba fade_in{kParchmentDeep.r, kParchmentDeep.g, kParchmentDeep.b, 255};
    const render::Rgba fade_out{kParchmentDeep.r, kParchmentDeep.g, kParchmentDeep.b, 0};
    renderer_->overlay_rect(hx, hy, hw * 0.50f, hh, fade_in);
    renderer_->overlay_gradient(hx + hw * 0.50f, hy, hw * 0.30f, hh, fade_in, fade_out, fade_out, fade_in);
    const float hb = y + header_h;
    const render::Rgba state_colour = card.is_state ? render::Rgba{card.color[0], card.color[1], card.color[2], 255} : kInkSoft;
    renderer_->overlay_rect(hx, hb - 4 * s, hw, 4 * s, state_colour);
    renderer_->overlay_rect(hx, hb, hw, 1.2f * s, kGold);

    const game::CardSymbol symbol = card.is_state ? game::card_symbol(registry, card.entity) : game::CardSymbol{};
    const float sym = 92 * s;
    if (card.is_state) {
        renderer_->overlay_rect(x + pad - 4 * s, y + pad - 4 * s, sym + 8 * s, sym + 8 * s, style::with_alpha(kParchment, 0.9f));
        draw_symbol_box(symbol, x + pad, y + pad, sym, sym, 1.0f, kInkSoft, true);
    } else {
        draw_hud_icon(HudIcon::Banner, x + pad + sym * 0.5f, y + pad + sym * 0.5f, sym * 0.6f, kInkSoft);
    }
    const float tx = x + pad + sym + 18 * s;
    const float close = 28 * s;
    card_close_box_ = {x + width - pad - close + 6 * s, y + 14 * s, x + width - pad + 6 * s, y + 14 * s + close};
    const float title_w = std::max(120 * s, x + width * 0.58f - tx);
    float title_size = 27 * s;
    if (wrap(card.title, title_w, title_size, true).size() > 2) title_size = 21 * s;
    float cy = y + pad + 2 * s;
    for (const std::string& l : wrap(card.title, title_w, title_size, true)) {
        ui_text(l, tx, cy + title_size * 0.82f, title_size, kWine, true);
        cy += title_size * 1.05f;
    }
    std::string kind = card.subtitle;
    if (!kind.empty()) kind[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(kind[0])));
    if (!card.government.empty()) kind += (kind.empty() ? "" : " · ") + card.government;
    cy += 2 * s;
    for (const std::string& l : wrap(kind, title_w, 14.5f * s)) {
        ui_text(l, tx, cy + 12 * s, 14.5f * s, kInkSoft);
        cy += 18 * s;
    }
    if (card.is_state && cy + 16 * s < hb - 8 * s) {
        for (const std::string& l : wrap(symbol.caption + " · " + symbol.status, title_w, 12.5f * s)) {
            if (cy + 16 * s > hb - 8 * s) break;
            ui_text(l, tx, cy + 11 * s, 12.5f * s, symbol.present ? kInkSoft : kWine);
            cy += 16 * s;
        }
    }
    {
        const float ccx = (card_close_box_.x0 + card_close_box_.x1) * 0.5f, ccy = (card_close_box_.y0 + card_close_box_.y1) * 0.5f;
        const bool hover = inside(card_close_box_, mouse_x_, mouse_y_);
        renderer_->overlay_rect(card_close_box_.x0, card_close_box_.y0, close, close, hover ? kWine : style::with_alpha(kGround, 0.85f));
        const float c5 = 8 * s;
        renderer_->overlay_line(ccx - c5, ccy - c5, ccx + c5, ccy + c5, 2.0f * s, kGoldBright);
        renderer_->overlay_line(ccx - c5, ccy + c5, ccx + c5, ccy - c5, 2.0f * s, kGoldBright);
        if (hover) tooltip_ = Tooltip{"Chiudi", "Esc"};
    }

    // --- tabs: a dark strip, the open one on parchment ----------------------------------------
    const float tab_size = 14.5f * s, row_h = 32 * s, tab_pad = 18 * s;
    std::vector<std::vector<std::size_t>> rows(1);
    {
        float used = 0;
        for (std::size_t i = 0; i < titles.size(); ++i) {
            const float tw = ui_width(titles[i], tab_size) + tab_pad;
            if (used + tw > hw && !rows.back().empty()) {
                rows.emplace_back();
                used = 0;
            }
            rows.back().push_back(i);
            used += tw;
        }
    }
    const float strip_y = hb + 1.2f * s;
    renderer_->overlay_rect(hx, strip_y, hw, row_h * static_cast<float>(rows.size()), kGround);
    card_tab_boxes_.assign(titles.size(), game::ScreenBox{0, 0, 0, 0});
    for (std::size_t r = 0; r < rows.size(); ++r) {
        // Each row is spread over the whole width, as the reference's tab strip.
        float total = 0;
        for (const std::size_t i : rows[r]) total += ui_width(titles[i], tab_size) + tab_pad;
        const float extra = rows[r].size() > 0 ? std::max(0.0f, (hw - total) / static_cast<float>(rows[r].size())) : 0.0f;
        float bx = hx;
        const float by = strip_y + static_cast<float>(r) * row_h;
        for (const std::size_t i : rows[r]) {
            const float tw = ui_width(titles[i], tab_size) + tab_pad + extra;
            const game::ScreenBox b{bx, by, bx + tw, by + row_h};
            const bool active = static_cast<int>(i) == tab;
            const bool hover = inside(b, mouse_x_, mouse_y_);
            if (active) renderer_->overlay_rect(b.x0 + 1 * s, b.y0 + 3 * s, tw - 2 * s, row_h - 3 * s, kParchment);
            else if (hover) renderer_->overlay_rect(b.x0 + 1 * s, b.y0 + 3 * s, tw - 2 * s, row_h - 3 * s, kBronze);
            renderer_->overlay_rect(b.x1 - 0.8f * s, b.y0 + 8 * s, 0.8f * s, row_h - 14 * s, kGoldDim);
            ui_text(titles[i], bx + (tw - ui_width(titles[i], tab_size)) * 0.5f, by + 21 * s, tab_size, active ? kWine : (hover ? kGoldBright : kGold));
            card_tab_boxes_[i] = b;
            bx += tw;
        }
    }
    const float area_y0 = strip_y + row_h * static_cast<float>(rows.size()) + 14 * s;
    const float area_y1 = bottom - 16 * s;

    // --- the page ------------------------------------------------------------------------------
    std::vector<Op> ops;
    std::vector<std::pair<game::ScreenBox, std::string>> actions, relations;
    std::vector<std::pair<game::ScreenBox, std::string>> relation_tips;
    // Rows of a tab that tell more on hover (a person, a family) or select on a click.
    std::vector<std::pair<game::ScreenBox, std::pair<std::string, std::string>>> row_tips;
    std::vector<std::pair<game::ScreenBox, std::string>> row_selects;
    cy = area_y0;
    auto text = [&](const std::string& t, float tx0, float size, render::Rgba color, bool caps = false, float leading = 0) {
        Op o;
        o.kind = Op::Text;
        o.x = tx0;
        o.y = cy;
        o.h = leading > 0 ? leading : size * 1.3f;
        o.text = t;
        o.size = size;
        o.color = color;
        o.caps = caps;
        ops.push_back(o);
    };
    auto paragraph = [&](const std::string& t, float tx0, float max_w, float size, float leading, render::Rgba color, bool caps = false) {
        for (const std::string& l : wrap(t, max_w, size, caps)) {
            text(l, tx0, size, color, caps, leading);
            cy += leading;
        }
    };
    auto rect = [&](float rx, float ry, float rw, float rh, render::Rgba c) {
        Op o;
        o.kind = Op::Rect;
        o.x = rx, o.y = ry, o.w = rw, o.h = rh, o.color = c;
        ops.push_back(o);
    };
    auto heading = [&](const std::string& t) {
        text(t, x + pad, 14 * s, kWine, true, 20 * s);
        rect(x + pad, cy + 19 * s, inner, 0.8f * s, kRuleInk);
        cy += 28 * s;
    };
    auto row_of = [](const game::CardSection& sec, const char* label) -> const game::CardRow* {
        for (const game::CardRow& r : sec.rows)
            if (r.label == label) return &r;
        return nullptr;
    };

    if (overview) {
        // Who governs (docs/rulers.md, docs/dynasties.md): names set in type, no faces.
        // The court of the simulation when a game runs, the scenario's record otherwise.
        const std::optional<game::CourtView> court =
            sim_ && dynasty_rules_ && card.is_state ? std::optional<game::CourtView>(game::court_view(sim_->state(), *dynasty_rules_, card.tag)) : std::nullopt;
        // A definition list: the label in small capitals, the value beside it.
        const float label_w = 92 * s;
        auto fact_line = [&](const std::string& label, const std::string& value, render::Rgba color) {
            if (value.empty()) return;
            text(label, x + pad, 11.5f * s, kWine, true, 18 * s);
            const float top = cy;
            paragraph(value, x + pad + label_w, inner - label_w, 14 * s, 18.5f * s, color);
            cy = std::max(cy, top + 18.5f * s);
        };
        auto capital_first = [](std::string t) {
            if (!t.empty()) t[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(t[0])));
            return t;
        };
        auto value_of = [](const std::string& line) {
            const auto at = line.find(": ");
            return at == std::string::npos ? line : line.substr(at + 2);
        };
        if (court && court->present && court->ruler) {
            const game::PersonView& ruler = *court->ruler;
            const game::RulerIdentity& id = ruler.identity;
            heading(ruler.title.empty() ? std::string("Sovrano") : capital_first(ruler.title));
            paragraph(id.full_name, x + pad, inner, 23 * s, 28 * s, kInk);
            cy += 6 * s;
            fact_line("Età", value_of(id.age), kInk);
            fact_line("Religione", value_of(id.religion), kInk);
            fact_line("Cultura", value_of(id.culture), kInk);
            fact_line("Regno", ruler.reign, kInk);
            fact_line("Casata", ruler.house, kInk);
            for (const auto& [name, what] : ruler.traits) fact_line("Tratto", name + ": " + what, kInk);
            cy += 2 * s;
            paragraph(id.origin, x + pad, inner, 12.5f * s, 16 * s, ruler.historical ? kInkSoft : kWine);
            cy += 12 * s;
            // The heir, set in from a thin rule, with his place in the line.
            if (court->heir) {
                const game::PersonView& heir = *court->heir;
                const float top = cy, ex = x + pad + 14 * s, ew = inner - 14 * s;
                text("Erede · 1° nella linea di successione", ex, 12 * s, kWine, true, 17 * s);
                cy += 18 * s;
                paragraph(heir.name, ex, ew, 17 * s, 21 * s, kInk);
                paragraph(heir.relation + " · " + heir.age + " · " + heir.house, ex, ew, 13.5f * s, 17.5f * s, kInkSoft);
                std::string traits;
                for (const auto& [name, what] : heir.traits) traits += (traits.empty() ? "" : ", ") + name;
                if (!traits.empty()) paragraph("Tratti: " + traits, ex, ew, 13 * s, 17 * s, kInkSoft);
                paragraph(heir.origin, ex, ew, 12.5f * s, 16 * s, heir.historical ? kInkSoft : kWine);
                rect(x + pad, top + 2 * s, 1.2f * s, cy - top - 4 * s, kRuleInk);
                cy += 14 * s;
            } else {
                paragraph(court->no_heir, x + pad, inner, 14 * s, 19 * s, kInkSoft);
                cy += 10 * s;
            }
        } else if (court && court->present && court->government) {
            // No ruler: a council, a vacancy, a contest, or no one identified in the sources.
            const game::RulerIdentity& g = *court->government;
            heading("Governo");
            paragraph(g.full_name, x + pad, inner, 21 * s, 26 * s, kInk);
            if (!g.title.empty()) paragraph(capital_first(g.title), x + pad, inner, 15 * s, 20 * s, kInkSoft);
            if (!g.origin.empty()) paragraph(g.origin, x + pad, inner, 13 * s, 17 * s, kInkSoft);
            cy += 14 * s;
        } else if (!card.head.rows.empty()) {
            // No game running: the scenario's record.
            heading(card.head.title);
            if (const game::CardRow* name = row_of(card.head, "Nome")) {
                paragraph(name->value, x + pad, inner, name->missing ? 17 * s : 23 * s, name->missing ? 22 * s : 28 * s, name->missing ? kInkSoft : kInk);
                if (!name->note.empty()) paragraph(name->note, x + pad, inner, 13 * s, 17 * s, kInkSoft);
            }
            cy += 6 * s;
            for (const char* label : {"Titolo", "In carica", "Età", "Religione", "Cultura", "Erede"})
                if (const game::CardRow* r = row_of(card.head, label))
                    fact_line(label, r->value + (r->missing && !r->note.empty() ? " (" + r->note + ")" : ""), r->missing ? kInkSoft : kInk);
            if (const game::CardRow* sure = row_of(card.head, "Certezza")) paragraph(sure->value, x + pad, inner, 13 * s, 17 * s, kInkSoft);
            cy += 16 * s;
        }

        // Key facts in two columns, each with its sign.
        struct Fact {
            HudIcon icon;
            std::string label, value;
            bool missing;
        };
        std::vector<Fact> facts;
        for (const game::CardRow& f : card.facts) {
            const std::string label = f.label == "Territorio discontinuo" ? "Territorio" : f.label;
            const HudIcon icon = label == "Capitale" ? HudIcon::Crown : (label == "Province" ? HudIcon::Banner : HudIcon::Flag);
            facts.push_back({icon, label, f.value + (f.note.empty() ? "" : " (" + f.note + ")"), f.missing});
        }
        for (const auto& [label, icon] : {std::pair{"Forma di governo", HudIcon::Scales}, std::pair{"Religione", HudIcon::Book}, std::pair{"Cultura", HudIcon::People}})
            if (const game::CardRow* r = game::find_row(card, label)) facts.push_back({icon, label, r->value, r->missing});
        if (sim_) {
            for (const game::Indicator& ind : game::strategic_indicators(sim_->state(), economy_rules_ ? &*economy_rules_ : nullptr, card.tag)) {
                if (ind.icon == game::IndicatorIcon::Treasury) facts.push_back({HudIcon::Coin, "Tesoro", ind.value + " ducati, " + ind.delta + " al mese", false});
                if (ind.icon == game::IndicatorIcon::Army) facts.push_back({HudIcon::Swords, "Esercito", ind.title, false});
                if (ind.icon == game::IndicatorIcon::Wars && ind.value != "0") facts.push_back({HudIcon::War, "Guerre", ind.tooltip, false});
            }
        }
        rect(x + pad, cy, inner, 1.0f * s, kRuleInk);
        cy += 12 * s;
        const float col_w = (inner - 16 * s) * 0.5f;
        for (std::size_t i = 0; i < facts.size(); i += 2) {
            const float top = cy;
            float lowest = top;
            for (std::size_t k = i; k < std::min(i + 2, facts.size()); ++k) {
                const Fact& f = facts[k];
                const float fx = x + pad + static_cast<float>(k - i) * (col_w + 16 * s);
                cy = top;
                Op icon;
                icon.kind = Op::Icon;
                icon.x = fx + 9 * s, icon.y = top, icon.w = 18 * s, icon.h = 18 * s;
                icon.icon = static_cast<int>(f.icon);
                icon.color = kInkSoft;
                ops.push_back(icon);
                text(f.label, fx + 26 * s, 12 * s, kInkSoft, true, 17 * s);
                cy += 17 * s;
                paragraph(f.value, fx + 26 * s, col_w - 26 * s, 15.5f * s, 20 * s, f.missing ? kInkSoft : kInk);
                lowest = std::max(lowest, cy);
            }
            cy = lowest + 10 * s;
        }

        // The dataset's description, in an inset.
        if (const game::CardRow* d = game::find_row(card, "Descrizione"); d && !d->missing) {
            const auto lines = wrap(d->value, inner - 28 * s, 15 * s);
            const float bh = static_cast<float>(lines.size()) * 21 * s + 22 * s;
            cy += 4 * s;
            rect(x + pad, cy, inner, bh, kRuleInk);
            rect(x + pad + 1 * s, cy + 1 * s, inner - 2 * s, bh - 2 * s, kParchmentDeep);
            const float box_top = cy;
            cy += 11 * s;
            for (const std::string& l : lines) {
                text(l, x + pad + 14 * s, 15 * s, kInk, false, 21 * s);
                cy += 21 * s;
            }
            cy = box_top + bh + 16 * s;
        }

        // Relations of the dataset and of the game, as their symbols.
        const auto marks = game::relation_marks(*campaign_, card.tag);
        for (const game::RelationSide side : {game::RelationSide::Bond, game::RelationSide::Hostile}) {
            std::vector<const game::RelationMark*> group;
            for (const game::RelationMark& m : marks)
                if (m.side == side) group.push_back(&m);
            heading(side == game::RelationSide::Bond ? "Alleanze e legami" : "Guerre e rivalità");
            if (group.empty()) {
                paragraph("Nessuno registrato nello scenario.", x + pad, inner, 14 * s, 19 * s, kInkSoft);
                cy += 8 * s;
                continue;
            }
            const float e = 42 * s, gap = 10 * s;
            float ex = x + pad;
            for (const game::RelationMark* m : group) {
                if (ex + e > x + width - pad) {
                    ex = x + pad;
                    cy += e + gap;
                }
                Op o;
                const auto symbol_it = state_symbols_.find(m->tag);
                if (symbol_it != state_symbols_.end() && symbol_it->second.present) {
                    o.kind = Op::Symbol;
                    o.symbol = symbol_it->second;
                } else {
                    const world::Nation* n = campaign_->nation(m->tag);
                    o.kind = Op::Rect;
                    o.color = n ? render::Rgba{n->color[0], n->color[1], n->color[2], 255} : kInkSoft;
                }
                o.x = ex, o.y = cy, o.w = e, o.h = e;
                rect(ex - 1.5f * s, cy - 1.5f * s, e + 3 * s, e + 3 * s, side == game::RelationSide::Hostile ? kBadInk : kInkSoft);
                ops.push_back(o);
                relations.push_back({{ex, cy, ex + e, cy + e}, m->tag});
                const world::Nation* n = campaign_->nation(m->tag);
                relation_tips.push_back({{ex, cy, ex + e, cy + e}, (n ? n->name : m->tag) + "|" + m->label});
                ex += e + gap;
            }
            cy += e + 16 * s;
        }
    } else {
        // Buttons first (the state the player governs), then the rows.
        if (!page->actions.empty()) {
            float bx = x + pad;
            const float bh = 32 * s, size = 15 * s;
            for (const game::CardAction& a : page->actions) {
                const float bw = ui_width(a.label, size) + 24 * s;
                if (bx + bw > x + width - pad) {
                    bx = x + pad;
                    cy += bh + 8 * s;
                }
                rect(bx, cy, bw, bh, a.enabled ? kWine : render::Rgba{196, 184, 152, 255});
                rect(bx, cy + bh - 2 * s, bw, 2 * s, kGold);
                const float keep = cy;
                cy += 9 * s;
                text(a.label, bx + 12 * s, size, a.enabled ? render::Rgba{244, 232, 204, 255} : render::Rgba{110, 96, 76, 255}, false, bh - 9 * s);
                cy = keep;
                actions.push_back({{bx, cy, bx + bw, cy + bh}, a.enabled ? a.id : std::string{"!" + a.reason}});
                bx += bw + 8 * s;
            }
            cy += bh + 10 * s;
            paragraph("Un clic su un pulsante spento spiega che cosa manca.", x + pad, inner, 13 * s, 18 * s, kInkSoft);
            cy += 6 * s;
        }
        const float label_w = 150 * s;
        for (const game::CardSection& section : page->sections) {
            heading(section.title);
            for (std::size_t c = 0; c < card.charts.size(); ++c) {
                if (card.charts[c].section != section.title) continue;
                Op o;
                o.kind = Op::Chart;
                o.x = x + pad, o.y = cy, o.w = inner, o.h = 120 * s;
                o.icon = static_cast<int>(c);
                ops.push_back(o);
                cy += o.h + 10 * s;
            }
            for (const game::CardRow& r : section.rows) {
                if (r.label == "Descrizione") {
                    paragraph(r.value, x + pad, inner, 15.5f * s, 21 * s, kInk);
                    cy += 8 * s;
                    continue;
                }
                const float top = cy;
                paragraph(r.label, x + pad, label_w - 12 * s, 13.5f * s, 18 * s, kInkSoft);
                const float label_bottom = cy;
                cy = top;
                paragraph(r.value, x + pad + label_w, inner - label_w, 15.5f * s, 20 * s, r.missing ? kInkSoft : (r.select.empty() ? kInk : kWine));
                if (!r.note.empty()) paragraph(r.note, x + pad + label_w, inner - label_w, 13 * s, 17 * s, kInkSoft);
                cy = std::max(cy, label_bottom) + 6 * s;
                const game::ScreenBox row_box{x + pad, top, x + pad + inner, cy - 4 * s};
                if (!r.tip.empty()) row_tips.push_back({row_box, {r.value, r.tip + (r.select.empty() ? "" : " Un clic per i dettagli.")}});
                if (!r.select.empty()) row_selects.push_back({row_box, "view:focus:" + r.select});
            }
            cy += 8 * s;
        }
    }

    // --- scroll and draw ------------------------------------------------------------------------
    const float page_h = cy - area_y0, view_h = area_y1 - area_y0;
    const float max_scroll = std::max(0.0f, page_h - view_h + 8 * s);
    card_scroll_ = std::clamp(card_scroll_, 0.0f, max_scroll);
    const float dy = -card_scroll_;
    auto visible = [&](float top, float h) { return top + dy >= area_y0 - 1 * s && top + dy + h <= area_y1 + 1 * s; };
    for (const Op& o : ops) {
        if (!visible(o.y, o.kind == Op::Text ? o.size * 1.1f : o.h)) continue;
        switch (o.kind) {
            case Op::Text: ui_text(o.text, o.x, o.y + dy + o.size * 0.82f, o.size, o.color, o.caps); break;
            case Op::Rect: renderer_->overlay_rect(o.x, o.y + dy, o.w, o.h, o.color); break;
            case Op::Symbol: draw_symbol_box(o.symbol, o.x, o.y + dy, o.w, o.h, 1.0f, kInkSoft, false); break;
            case Op::Icon: draw_hud_icon(static_cast<HudIcon>(o.icon), o.x, o.y + dy + o.h * 0.5f, o.w, o.color); break;
            case Op::Chart: draw_card_chart(card.charts[static_cast<std::size_t>(o.icon)], o.x, o.y + dy, o.w, o.h); break;
        }
    }
    for (const auto& [b, id] : actions)
        if (visible(b.y0, b.y1 - b.y0)) card_action_boxes_.push_back({{b.x0, b.y0 + dy, b.x1, b.y1 + dy}, id});
    for (const auto& [b, id] : row_selects)
        if (visible(b.y0, b.y1 - b.y0)) card_action_boxes_.push_back({{b.x0, b.y0 + dy, b.x1, b.y1 + dy}, id});
    for (const auto& [b, tip] : row_tips) {
        const game::ScreenBox shown{b.x0, b.y0 + dy, b.x1, b.y1 + dy};
        if (visible(b.y0, b.y1 - b.y0) && inside(shown, mouse_x_, mouse_y_)) tooltip_ = Tooltip{tip.first, tip.second};
    }
    for (std::size_t i = 0; i < relations.size(); ++i) {
        const game::ScreenBox& b = relations[i].first;
        if (!visible(b.y0, b.y1 - b.y0)) continue;
        const game::ScreenBox shown{b.x0, b.y0 + dy, b.x1, b.y1 + dy};
        card_relation_boxes_.push_back({shown, relations[i].second});
        if (inside(shown, mouse_x_, mouse_y_)) {
            const std::string& tip = relation_tips[i].second;
            const auto bar = tip.find('|');
            tooltip_ = Tooltip{tip.substr(0, bar), tip.substr(bar + 1) + ". Un clic apre il suo pannello."};
        }
    }
    if (max_scroll > 0) {
        // A thin rail on the right edge: where the page is.
        const float tx0 = x + width - 11 * s;
        renderer_->overlay_rect(tx0, area_y0, 2 * s, view_h, kRuleInk);
        const float thumb = std::max(24 * s, view_h * view_h / (page_h + 8 * s));
        const float at = area_y0 + (view_h - thumb) * (card_scroll_ / max_scroll);
        renderer_->overlay_rect(tx0 - 1 * s, at, 4 * s, thumb, kGoldDim);
    }
    card_box_ = {x - 2 * s, y - 2 * s, x + width + 2 * s, bottom + 2 * s};
    card_drawn_ = true;
}

bool Application::state_card_click(float wx, float wy) {
    if (!on_state_card(wx, wy)) return false;
    const float x = wx * pixel_scale_, y = wy * pixel_scale_;
    if (inside(card_close_box_, x, y)) {
        close_state_card();
        return true;
    }
    for (std::size_t i = 0; i < card_tab_boxes_.size(); ++i) {
        if (inside(card_tab_boxes_[i], x, y) && state_.open) {
            state_.tab = static_cast<int>(i);
            card_tab_request_.clear();
            card_scroll_ = 0;
        }
    }
    for (const auto& [box, tag] : card_relation_boxes_) {
        if (!inside(box, x, y)) continue;
        open_nation_panel(tag, "Panoramica");
        return true;
    }
    for (const auto& [box, id] : card_action_boxes_) {
        if (!inside(box, x, y)) continue;
        if (!id.empty() && id[0] == '!') {  // disabled: say what is missing
            notify("Non possibile: " + id.substr(1));
        } else if (id.rfind("view:focus:", 0) == 0) {  // a person or a family of the "Politica" tab: no game action
            politics_focus_ = id.substr(11);
            card_scroll_ = 0;
        } else if (id.rfind("pol:", 0) == 0 && sim_ && politics_rules_ && dynasty_rules_) {  // a political decision of the state played
            const sim::ActionResult r = sim::political_action(sim_->state(), *politics_rules_, *dynasty_rules_, sim_->state().player, id.substr(4));
            notify(r.ok ? "Fatto: " + sim_->state().polities.at(sim_->state().player).history.back().substr(11) : "Non possibile: " + r.reason);
        } else if (id.rfind("view:range:", 0) == 0) {  // how much of the evolution the chart shows: no game action
            const std::string r = id.substr(11);
            history_range_ = r == "1y" ? game::HistoryRange::OneYear : (r == "10y" ? game::HistoryRange::TenYears : game::HistoryRange::Game);
        } else if (sim_ && economy_rules_) {
            const game::MarketRules market_rules{goods_rules_ ? &*goods_rules_ : nullptr, trade_rules_ ? &*trade_rules_ : nullptr,
                                                 merchant_rules_ ? &*merchant_rules_ : nullptr, policy_rules_ ? &*policy_rules_ : nullptr};
            const sim::ActionResult r = game::run_card_action(sim_->state(), *economy_rules_, sim_->state().player, id, military_rules_ ? &*military_rules_ : nullptr,
                                                              diplomacy_rules_ ? &*diplomacy_rules_ : nullptr, movement_graph_.get(), &market_rules);
            // An investment shows at once on the economic and evolution maps.
            if (r.ok && render::thematic(mode_)) refresh_thematic();
            notify(r.ok ? "Fatto: " + sim_->state().log.back().text : "Non possibile: " + r.reason);
        }
        break;
    }
    return true;  // a click on the card never selects the map below it
}

}  // namespace aeternum::app

#include "ui/components.hpp"

#include <algorithm>
#include <cmath>

namespace aeternum::ui {

namespace {

float tok(const Context& ctx, const char* token) { return ctx.theme().size(token); }
Rgba col(const Context& ctx, const char* token, float alpha = 1.0f) { return ctx.theme().color(token, alpha); }

float aligned_x(Context& ctx, const Rect& r, const std::string& s, const TextStyle& st) {
    if (st.align == Align::Center) return r.x + (r.w - ctx.text_width(st.face, st.size, s, st.tabular)) * 0.5f;
    if (st.align == Align::End) return r.x + r.w - ctx.text_width(st.face, st.size, s, st.tabular);
    return r.x;
}

// IM FELL is for titles: they take the title line height.
const char* line_kind(Face face) { return face == Face::Historic || face == Face::HistoricCaps ? "title" : "body"; }

}  // namespace

TextStyle text_style(const Context& ctx, Face face, const char* size_token, const char* color_token, Align align, bool tabular) {
    return TextStyle{face, tok(ctx, size_token), col(ctx, color_token), align, tabular};
}

void focus_ring(Context& ctx, const std::string& id, const Rect& r) {
    if (!ctx.focus().visible() || ctx.focus().focused() != id) return;
    const float o = 3.0f;
    ctx.frame(Rect{r.x - o, r.y - o, r.w + 2 * o, r.h + 2 * o}, tok(ctx, "border.focus"), col(ctx, "focus.ring"), tok(ctx, "radius.control") + o);
}

std::vector<std::string> wrap_lines(Context& ctx, Face face, float size, const std::string& text, float width) {
    std::vector<std::string> out;
    const auto fits = [&](const std::string& s) { return ctx.text_width(face, size, s) <= width; };
    const auto natural = [](char ch) { return ch == '/' || ch == '_' || ch == '-' || ch == '.' || ch == ':' || ch == '|' || ch == ',' || ch == ';'; };
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        const std::string para = text.substr(start, end - start);
        std::string line;
        std::size_t pos = 0;
        while (pos <= para.size()) {
            std::size_t next = para.find(' ', pos);
            if (next == std::string::npos) next = para.size();
            std::string word = para.substr(pos, next - pos);
            pos = next + 1;
            if (word.empty()) continue;
            const std::string candidate = line.empty() ? word : line + " " + word;
            if (fits(candidate)) {
                line = candidate;
                continue;
            }
            if (!line.empty()) out.push_back(line);
            line.clear();
            // A word wider than the line: the longest piece that fits, ending after a natural break when there is one.
            while (!fits(word)) {
                std::size_t fit = 0, at_break = 0;
                for (std::size_t i = 1; i <= word.size(); ++i) {
                    if (i < word.size() && (static_cast<unsigned char>(word[i]) & 0xC0) == 0x80) continue;  // inside a letter
                    if (!fits(word.substr(0, i))) break;
                    fit = i;
                    if (natural(word[i - 1])) at_break = i;
                }
                std::size_t cut = at_break > 0 ? at_break : fit;
                if (cut == 0) {  // not even one letter fits: one letter per line
                    cut = 1;
                    while (cut < word.size() && (static_cast<unsigned char>(word[cut]) & 0xC0) == 0x80) ++cut;
                }
                out.push_back(word.substr(0, cut));
                word.erase(0, cut);
            }
            line = word;
        }
        out.push_back(line);
        start = end + 1;
    }
    return out;
}

// ---------------------------------------------------------------- button

bool button(Context& ctx, const std::string& id, const std::string& label, const Rect& r, const ButtonOptions& o) {
    const Interaction in = ctx.interact(id, r, o.enabled, true);
    const bool hovered = in.hovered, pressed = in.pressed;
    const char* bg = nullptr;
    const char* fg = "text.primary";
    const ButtonStyle style = o.selected ? ButtonStyle::Primary : o.style;
    switch (style) {
        case ButtonStyle::Primary:
            bg = pressed ? "button.gold.pressed" : hovered ? "button.gold.hover" : "button.gold";
            fg = pressed ? "text.primary" : "ink.document";
            break;
        case ButtonStyle::Secondary: bg = pressed ? "surface.secondary" : hovered ? "button.secondary.hover" : "button.secondary"; break;
        case ButtonStyle::Danger: bg = pressed ? "button.danger" : hovered ? "button.danger.hover" : "button.danger"; break;
        case ButtonStyle::Quiet:
            bg = pressed ? "surface.sunken" : hovered ? "surface.raised" : nullptr;
            fg = hovered || pressed ? "text.primary" : "text.secondary";
            break;
    }
    if (!o.enabled) {
        bg = style == ButtonStyle::Quiet ? nullptr : "button.disabled";
        fg = "text.disabled";
    }
    const float radius = tok(ctx, "radius.control");
    // Phase 2.14: the hover colour comes in and goes out over ~100 ms (at once with reduced motion); pressed and
    // disabled change at once.
    WidgetState& hs = ctx.state(id);
    const float target = hovered && o.enabled ? 1.0f : 0.0f;
    hs.hover = ctx.reduced_motion() ? target : target > hs.hover ? std::min(target, hs.hover + ctx.dt() / 0.1f) : std::max(target, hs.hover - ctx.dt() / 0.12f);
    if (!o.enabled || pressed) {
        if (bg != nullptr) ctx.fill(r, col(ctx, bg), radius);
    } else {
        const char* rest = style == ButtonStyle::Primary ? "button.gold" : style == ButtonStyle::Secondary ? "button.secondary" : style == ButtonStyle::Danger ? "button.danger" : nullptr;
        const char* over = style == ButtonStyle::Primary ? "button.gold.hover" : style == ButtonStyle::Secondary ? "button.secondary.hover" : style == ButtonStyle::Danger ? "button.danger.hover" : "surface.raised";
        if (rest != nullptr) ctx.fill(r, col(ctx, rest), radius);
        if (hs.hover > 0.0f) ctx.fill(r, col(ctx, over, hs.hover), radius);
    }
    // A light top edge on raised buttons: they read as pressable, not as flat boxes.
    if (bg != nullptr && o.enabled && style != ButtonStyle::Quiet && !pressed) {
        ctx.fill(Rect{r.x + radius, r.y + 1, r.w - 2 * radius, 1}, col(ctx, "text.primary", 0.10f));
    }
    if (style == ButtonStyle::Secondary && o.enabled) ctx.frame(r, tok(ctx, "border.hairline"), col(ctx, hovered ? "text.gold" : "accent.gold"), radius);
    focus_ring(ctx, id, r);

    const bool compact = r.h < tok(ctx, "control.standard") - 1;
    const float size = compact ? tok(ctx, "font.sm") : tok(ctx, "font.md");
    const float pad = compact ? tok(ctx, "space.2") : tok(ctx, "space.3");
    const float icon = o.icon.empty() ? 0.0f : std::min(compact ? tok(ctx, "icon.sm") : tok(ctx, "icon.md"), r.h - 2 * tok(ctx, "space.1"));
    const float gap = icon > 0 && !label.empty() ? tok(ctx, "space.2") : 0.0f;
    std::string shown = label.empty() ? label : ctx.ellipsize(Face::UiBold, size, label, std::max(0.0f, r.w - pad * 2 - icon - gap));
    // When the label does not fit next to its icon, the icon stays and the label goes to the tooltip.
    const float content = icon + (shown.empty() ? 0.0f : gap + ctx.text_width(Face::UiBold, size, shown));
    float x = r.x + (r.w - content) * 0.5f;
    if (icon > 0) {
        ctx.icon(o.icon, Rect{x, r.y + (r.h - icon) * 0.5f, icon, icon}, col(ctx, fg));
        x += icon + gap;
    }
    if (!shown.empty()) ctx.text(Face::UiBold, size, shown, x, ctx.centred_baseline(Face::UiBold, size, r.y, r.h), col(ctx, fg));

    // The tooltip says what the label does not: description, consequence, why it is disabled, its keys.
    TooltipContent tip;
    if (!o.description.empty() || !o.consequence.empty() || !o.command.empty() || (!o.enabled && !o.reason.empty()) || shown != label) {
        tip.title = label;
        tip.text = o.description;
        tip.consequence = o.consequence;
        if (!o.enabled) tip.reason = o.reason;
        tip.shortcut = o.command;
    }
    ctx.tooltip(id, std::move(tip));
    if (in.triggered() && o.cue != nullptr) ctx.cue(o.cue);  // phase 2.14
    return in.triggered();
}

bool icon_button(Context& ctx, const std::string& id, const std::string& icon, const Rect& r, ButtonOptions o) {
    o.icon = icon;
    // An icon alone needs a name: the registry's, unless the caller says more.
    const IconSpec* spec = Icons::spec(icon);
    const std::string name = spec != nullptr ? spec->tooltip : std::string();
    const bool triggered = button(ctx, id, {}, r, o);
    TooltipContent tip;
    tip.title = name;
    tip.text = o.description;
    tip.consequence = o.consequence;
    if (!o.enabled) tip.reason = o.reason;
    tip.shortcut = o.command;
    ctx.tooltip(id, std::move(tip));
    return triggered;
}

// ---------------------------------------------------------------- text

void label(Context& ctx, const Rect& r, const std::string& text, const TextStyle& st, const std::string& id) {
    const std::string shown = ctx.ellipsize(st.face, st.size, text, r.w);
    if (!id.empty()) {
        (void)ctx.interact(id, r, true, false);
        if (shown != text) ctx.tooltip(id, text);
    }
    ctx.text(st.face, st.size, shown, aligned_x(ctx, r, shown, st), ctx.centred_baseline(st.face, st.size, r.y, r.h), st.color, st.tabular);
}

float paragraph(Context& ctx, const Rect& r, const std::string& text, const TextStyle& st) {
    const float lh = ctx.line_height(st.face, st.size, line_kind(st.face));
    float y = r.y;
    for (const std::string& line : ctx.wrap(st.face, st.size, text, r.w)) {
        ctx.text(st.face, st.size, line, aligned_x(ctx, r, line, st), ctx.centred_baseline(st.face, st.size, y, lh), st.color, st.tabular);
        y += lh;
    }
    return y - r.y;
}

float paragraph_height(Context& ctx, float width, const std::string& text, const TextStyle& st) {
    return ctx.line_height(st.face, st.size, line_kind(st.face)) * static_cast<float>(ctx.wrap(st.face, st.size, text, width).size());
}

// ---------------------------------------------------------------- surfaces

Rect panel(Context& ctx, const std::string& id, const Rect& r, const std::string& title) {
    ctx.block(id, r);  // empty areas too: a click on the panel never reaches the map
    const float radius = tok(ctx, "radius.panel");
    ctx.fill(r, col(ctx, "surface.primary", 0.97f), radius);
    // Phase 2.15: a working surface has one thin rule; the ornament (double rule, corner lozenges) is for the modal
    // windows only, where a question or a document is a formal moment. Repeated on every panel it was decoration.
    ctx.frame(r, tok(ctx, "border.hairline"), col(ctx, "accent.gold", 0.6f), radius);
    Rect inner = inset(r, Insets::all(tok(ctx, "space.4")));
    if (!title.empty()) {
        const float size = tok(ctx, "font.xl");
        const Rect band = take_top(inner, ctx.line_height(Face::Historic, size, "title") + tok(ctx, "space.1"), tok(ctx, "space.2"));
        label(ctx, band, title, TextStyle{Face::Historic, size, col(ctx, "text.gold"), Align::Start, false}, id + ".title");
        ctx.fill(Rect{band.x, band.y + band.h, band.w, tok(ctx, "border.hairline")}, col(ctx, "line.subtle"));
    }
    return inner;
}

void frame_box(Context& ctx, const Rect& r, bool document) {
    const float hair = tok(ctx, "border.hairline");
    if (document) {
        ctx.fill(r, col(ctx, "surface.document"), tok(ctx, "radius.control"));
        ctx.frame(r, hair * 2, col(ctx, "document.rule"), tok(ctx, "radius.control"));
        ctx.frame(inset(r, Insets::all(tok(ctx, "space.1"))), hair, col(ctx, "document.rule"));
        return;
    }
    ctx.ornament_frame(r);
}

SidePanel side_panel(Context& ctx, const std::string& id, const Rect& column, const SidePanelSpec& spec) {
    SidePanel out;
    WidgetState& width_state = ctx.state(id);
    WidgetState& fold = ctx.state(id + ".collapsed");
    out.collapsed = fold.open;
    // The map keeps at least half of the column: the maximum never takes it, the minimum always applies.
    const float max_w = std::max(spec.min_width, std::min(spec.max_width, column.w * 0.5f));
    if (width_state.value <= 0) width_state.value = spec.default_width;
    width_state.value = std::clamp(width_state.value, spec.min_width, max_w);
    const float pad = tok(ctx, "space.4"), gap = tok(ctx, "space.2"), button = tok(ctx, "control.compact");
    const bool right = spec.edge == Edge::Right;
    const float strip = button + 2 * gap;
    // Resizing first, so this frame is laid out at the new width: the inner edge dragged, or the arrows once it has
    // the keyboard focus (the arrow moves the edge: Left widens a right panel, Right narrows it, and the reverse).
    const std::string rid = id + ".resize";
    const bool edge_keys = spec.resizable && !out.collapsed && ctx.focus().focused() == rid && ctx.focus().visible();
    if (spec.resizable && !out.collapsed) {
        if (ctx.pressed_now(rid)) width_state.anchor = width_state.value;
        if (ctx.dragging(rid)) {
            const float moved = ctx.mouse_x() - ctx.press_x();
            width_state.value = std::clamp(width_state.anchor + (right ? -moved : moved), spec.min_width, max_w);
        }
        if (edge_keys) {
            const float stepw = tok(ctx, "space.4") * (right ? 1.0f : -1.0f);
            if (ctx.key(Key::Left)) width_state.value = std::clamp(width_state.value + stepw, spec.min_width, max_w);
            if (ctx.key(Key::Right)) width_state.value = std::clamp(width_state.value - stepw, spec.min_width, max_w);
        }
    }
    const float w = out.collapsed ? strip : width_state.value;
    out.width = w;
    out.frame = Rect{right ? column.x + column.w - w + spec.offset : column.x - spec.offset, column.y, w, column.h};
    const Rect& f = out.frame;

    ctx.block(id, f);  // empty areas too: a click on the panel never reaches the map
    // Lifted off the map on its inner side, then the surface and the ornament.
    ctx.fill(Rect{right ? f.x - 4 : f.x + f.w, f.y, 4, f.h}, col(ctx, "surface.overlay", 0.5f));
    ctx.fill(f, col(ctx, "surface.primary", 0.97f), tok(ctx, "radius.panel"));
    ctx.frame(f, tok(ctx, "border.hairline"), col(ctx, "accent.gold", 0.6f), tok(ctx, "radius.panel"));  // phase 2.15: no ornament (see panel)

    if (out.collapsed) {
        ButtonOptions o = ButtonOptions::of(ButtonStyle::Quiet);
        o.description = spec.title;
        if (icon_button(ctx, id + ".expand", right ? "panel.expand" : "panel.collapse", Rect{f.x + gap, f.y + gap, button, button}, o)) fold.open = false;
        if (spec.emblem != 0) {  // fitted to the strip, its proportions kept
            const float ew = f.w - 2 * gap, eh = ew / std::max(0.2f, spec.emblem_aspect);
            const Rect e{f.x + gap, f.y + gap * 2 + button, ew, eh};
            if (spec.emblem_plate.a > 0) ctx.fill(e, spec.emblem_plate);
            ctx.image(spec.emblem, e);
            ctx.frame(e, tok(ctx, "border.hairline"), col(ctx, "accent.gold"));
        }
        return out;
    }

    // The inner edge: where the drag starts; highlighted while it is used.
    if (spec.resizable) {
        const Rect handle{right ? f.x - 3 : f.x + f.w - 5, f.y, 8, f.h};
        const Interaction h = ctx.interact(rid, handle, true, true);
        if (h.hovered || ctx.dragging(rid) || edge_keys) {
            ctx.fill(Rect{right ? f.x : f.x + f.w - 2, f.y + tok(ctx, "radius.panel"), 2, f.h - 2 * tok(ctx, "radius.panel")}, col(ctx, "text.gold"));
            const float is = tok(ctx, "icon.sm");
            ctx.icon("panel.resize", Rect{(right ? f.x : f.x + f.w) - is * 0.5f, f.y + f.h * 0.5f - is * 0.5f, is, is}, col(ctx, "text.gold"));
        }
        TooltipContent tip;
        tip.title = "Larghezza del pannello";
        tip.text = "Trascina il bordo, oppure usa le frecce quando è selezionato.";
        ctx.tooltip(rid, std::move(tip));
    }

    // Header: emblem, title (IM FELL 24), subtitle (14); collapse and close at the top of the other side.
    Rect inner = inset(f, Insets::all(pad));
    const float title_size = tok(ctx, "font.xl"), sub_size = tok(ctx, "font.sm");
    const float title_h = ctx.line_height(Face::Historic, title_size, "title"), sub_h = ctx.line_height(Face::Ui, sub_size);
    const float emblem_h = spec.emblem != 0 ? 48.0f : 0.0f;
    // The name of the state is the first thing to read: it wraps to a second line rather than being cut.
    const float text_w = f.w - 2 * pad - (spec.emblem != 0 ? emblem_h * spec.emblem_aspect + tok(ctx, "space.3") : 0.0f) -
                         (spec.closable ? button : 0.0f) - (spec.collapsible ? button : 0.0f) - gap - 4.0f;
    auto title_lines = ctx.wrap(Face::Historic, title_size, spec.title, std::max(10.0f, text_w));
    if (title_lines.size() > 2) {
        std::string rest;
        for (std::size_t k = 1; k < title_lines.size(); ++k) rest += (k > 1 ? " " : "") + title_lines[k];
        title_lines.resize(2);
        title_lines[1] = rest;  // cut with "..." by the label below, with the whole name in its tooltip
    }
    const float header_h = std::max(emblem_h, title_h * static_cast<float>(title_lines.size()) + (spec.subtitle.empty() ? 0.0f : sub_h * 2));
    out.header = take_top(inner, header_h, gap);
    Rect head = out.header;
    Rect buttons = take_right(head, (spec.closable ? button : 0.0f) + (spec.collapsible ? button : 0.0f) + (spec.closable && spec.collapsible ? 4.0f : 0.0f), gap);
    if (spec.closable) {
        ButtonOptions o = ButtonOptions::of(ButtonStyle::Quiet);
        o.command = spec.close_command;
        if (icon_button(ctx, id + ".close", "action.close", take_right(buttons, button, 4.0f) /* square */, o)) out.closed = true;
    }
    if (spec.collapsible) {
        ButtonOptions o = ButtonOptions::of(ButtonStyle::Quiet);
        o.description = "Lascia più spazio alla mappa; il pannello resta aperto come una striscia.";
        if (icon_button(ctx, id + ".collapse", right ? "panel.collapse" : "panel.expand", take_right(buttons, button), o)) fold.open = true;
    }
    if (spec.emblem != 0) {
        const Rect e = take_left(head, emblem_h * spec.emblem_aspect, tok(ctx, "space.3"));
        const Rect img{e.x, e.y, e.w, emblem_h};
        if (spec.emblem_plate.a > 0) ctx.fill(img, spec.emblem_plate);
        ctx.image(spec.emblem, img);
        ctx.frame(img, tok(ctx, "border.hairline"), col(ctx, "accent.gold"));
    }
    for (std::size_t k = 0; k < title_lines.size(); ++k) {
        label(ctx, take_top(head, title_h), title_lines[k], TextStyle{Face::Historic, title_size, col(ctx, "text.gold"), Align::Start, false},
              k + 1 == title_lines.size() ? id + ".title" : std::string());
    }
    if (title_lines.size() > 1) ctx.tooltip(id + ".title", spec.title);
    if (!spec.subtitle.empty()) {
        // Two lines at most; the rest is in the tooltip of the second.
        const auto lines = ctx.wrap(Face::Ui, sub_size, spec.subtitle, head.w);
        for (std::size_t i = 0; i < lines.size() && i < 2; ++i) {
            std::string text = lines[i];
            if (i == 1 && lines.size() > 2) {
                std::string rest;
                for (std::size_t k = 1; k < lines.size(); ++k) rest += (k > 1 ? " " : "") + lines[k];
                text = rest;
            }
            label(ctx, take_top(head, sub_h), text, text_style(ctx, Face::Ui, "font.sm", "text.secondary"), i == 1 ? id + ".subtitle" : std::string());
        }
    }
    ctx.fill(Rect{f.x + pad, out.header.y + out.header.h + gap * 0.5f, f.w - 2 * pad, tok(ctx, "border.hairline")}, col(ctx, "line.subtle"));

    if (spec.footer_height > 0) {
        out.footer = take_bottom(inner, spec.footer_height, gap);
        ctx.fill(Rect{f.x + pad, out.footer.y - gap * 0.5f, f.w - 2 * pad, tok(ctx, "border.hairline")}, col(ctx, "line.subtle"));
    }
    out.body = inner;
    return out;
}

// ---------------------------------------------------------------- tabs

TabBarResult tab_bar(Context& ctx, const std::string& id, const std::vector<std::string>& labels, int active, const Rect& r,
                     const std::string& more_label) {
    std::vector<Tab> tabs;
    for (const std::string& l : labels) tabs.push_back(Tab{l, true, {}});
    return tab_bar(ctx, id, tabs, active, r, more_label);
}

TabBarResult tab_bar(Context& ctx, const std::string& id, const std::vector<Tab>& tabs, int active, const Rect& r, const std::string& more_label) {
    TabBarResult res;
    const float size = tok(ctx, "font.md"), pad = tok(ctx, "space.4"), rule = tok(ctx, "border.focus");
    const float chevron = tok(ctx, "icon.sm");
    ctx.fill(r, col(ctx, "surface.secondary"));
    ctx.fill(Rect{r.x, r.y + r.h - 1, r.w, 1}, col(ctx, "line.subtle"));
    std::vector<float> w;
    float total = 0;
    for (const Tab& t : tabs) total += w.emplace_back(ctx.text_width(Face::UiBold, size, t.label) + pad * 2);
    const float more_w = ctx.text_width(Face::UiBold, size, more_label) + pad * 2 + chevron + tok(ctx, "space.1");
    const int n = static_cast<int>(tabs.size());
    int shown = n;
    if (total > r.w) {  // the tabs that fit with room for "More", in order
        float used = 0;
        shown = 0;
        while (shown < n && used + w[static_cast<std::size_t>(shown)] <= r.w - more_w) used += w[static_cast<std::size_t>(shown++)];
    }
    res.inline_count = shown;
    res.overflow = n - shown;

    // Left and Right from a focused tab: the next enabled tab, chosen and focused.
    const auto step_from = [&](int from, int dir) {
        for (int k = from + dir; k >= 0 && k < n; k += dir) {
            if (tabs[static_cast<std::size_t>(k)].enabled) return k;
        }
        return -1;
    };
    const auto keyboard = [&](int i, const Interaction& in) {
        if (!in.focused || !ctx.focus().visible()) return;
        const int to = ctx.key(Key::Left) ? step_from(i, -1) : ctx.key(Key::Right) ? step_from(i, 1) : -1;
        if (to < 0) return;
        res.clicked = to;
        ctx.cue("ui.select");
        ctx.focus().set(to < shown ? id + "." + std::to_string(to) : id + ".more", true);
    };

    float x = r.x;
    for (int i = 0; i < shown; ++i) {
        const Tab& tab = tabs[static_cast<std::size_t>(i)];
        const std::string tid = id + "." + std::to_string(i);
        const Rect t{x, r.y, w[static_cast<std::size_t>(i)], r.h};
        const Interaction in = ctx.interact(tid, t, tab.enabled);
        const bool on = i == active;
        if (in.hovered && !on && tab.enabled) ctx.fill(t, col(ctx, "button.secondary.hover"));
        if (on) {
            ctx.fill(t, col(ctx, "surface.primary", 0.55f));
            ctx.fill(Rect{t.x, t.y + t.h - rule, t.w, rule}, col(ctx, "accent.gold"));  // shape, not only colour
        }
        ctx.text(Face::UiBold, size, tab.label, t.x + pad, ctx.centred_baseline(Face::UiBold, size, t.y, t.h),
                 col(ctx, !tab.enabled ? "text.disabled" : on ? "text.primary" : "text.secondary"));
        if (!tab.enabled && !tab.reason.empty()) ctx.tooltip(tid, TooltipContent{tab.label, {}, {}, tab.reason, {}});
        focus_ring(ctx, tid, inset(t, Insets::all(3.0f)));
        if (in.triggered()) {
            res.clicked = i;
            ctx.cue("ui.select");
        }
        keyboard(i, in);
        x += t.w;
    }
    if (res.overflow == 0) {
        if (ctx.menu_open(id)) ctx.close_menu();
        return res;
    }
    const std::string mid = id + ".more";
    const bool active_hidden = active >= shown;
    const Rect m{r.x + r.w - more_w, r.y, more_w, r.h};
    const Interaction in = ctx.interact(mid, m);
    if (in.hovered || ctx.menu_open(id)) ctx.fill(m, col(ctx, "button.secondary.hover"));
    if (active_hidden) ctx.fill(Rect{m.x, m.y + m.h - rule, m.w, rule}, col(ctx, "accent.gold"));
    ctx.text(Face::UiBold, size, more_label, m.x + pad, ctx.centred_baseline(Face::UiBold, size, m.y, m.h),
             col(ctx, active_hidden ? "text.primary" : "text.secondary"));
    ctx.icon(ctx.menu_open(id) ? "nav.less" : "nav.more", Rect{m.x + m.w - pad - chevron, m.y + (m.h - chevron) * 0.5f, chevron, chevron});
    {
        TooltipContent tip;
        tip.title = more_label;
        std::string names;
        for (int i = shown; i < n; ++i) names += (i > shown ? ", " : "") + tabs[static_cast<std::size_t>(i)].label;
        tip.text = names;
        ctx.tooltip(mid, std::move(tip));
    }
    focus_ring(ctx, mid, inset(m, Insets::all(3.0f)));
    if (in.triggered()) {
        if (ctx.menu_open(id)) ctx.close_menu();
        else ctx.open_menu(id);
    }
    if (active_hidden) keyboard(active, in);
    if (ctx.menu_open(id)) {
        const Layer was = ctx.layer();
        ctx.set_layer(Layer::Overlay);
        const float row = tok(ctx, "control.standard");
        float menu_w = more_w;
        for (int i = shown; i < n; ++i) menu_w = std::max(menu_w, w[static_cast<std::size_t>(i)] + pad);
        const Rect menu{r.x + r.w - menu_w, r.y + r.h, menu_w, row * static_cast<float>(res.overflow) + tok(ctx, "space.2")};
        ctx.block(id + ".menu", menu);
        ctx.fill(Rect{menu.x + 2, menu.y + 3, menu.w, menu.h}, col(ctx, "surface.overlay"), tok(ctx, "radius.control"));
        ctx.fill(menu, col(ctx, "surface.primary"), tok(ctx, "radius.control"));
        ctx.frame(menu, tok(ctx, "border.hairline"), col(ctx, "accent.gold"), tok(ctx, "radius.control"));
        for (int i = shown; i < n; ++i) {
            const Tab& tab = tabs[static_cast<std::size_t>(i)];
            const std::string tid = id + "." + std::to_string(i);
            const Rect rb{menu.x, menu.y + tok(ctx, "space.1") + row * static_cast<float>(i - shown), menu.w, row};
            const Interaction it = ctx.interact(tid, rb, tab.enabled);
            if (it.hovered && tab.enabled) ctx.fill(rb, col(ctx, "button.secondary.hover"));
            if (i == active) ctx.fill(Rect{rb.x, rb.y + 6, rule, rb.h - 12}, col(ctx, "accent.gold"));
            ctx.text(Face::UiBold, size, tab.label, rb.x + pad, ctx.centred_baseline(Face::UiBold, size, rb.y, rb.h),
                     col(ctx, !tab.enabled ? "text.disabled" : i == active ? "text.gold" : "text.primary"));
            if (!tab.enabled && !tab.reason.empty()) ctx.tooltip(tid, TooltipContent{tab.label, {}, {}, tab.reason, {}});
            focus_ring(ctx, tid, inset(rb, Insets::all(3.0f)));
            if (it.triggered()) {
                res.clicked = i;
                ctx.close_menu();
            }
        }
        ctx.set_layer(was);
    }
    return res;
}

// ---------------------------------------------------------------- scrolling

Scroll begin_scroll(Context& ctx, const std::string& id, const Rect& r, float content, float step) {
    WidgetState& st = ctx.state(id);
    const float wheel = ctx.wheel_on(id, r);
    const float max_scroll = std::max(0.0f, content - r.h);
    const bool bar = max_scroll > 0;
    const float bar_w = bar ? 12.0f : 0.0f;
    st.scroll -= wheel * step;
    if (bar) {
        // The bar: a track along the right edge and a thumb as tall as the share of the content in view.
        const Rect track{r.x + r.w - bar_w, r.y, bar_w, r.h};
        const float thumb_h = std::max(28.0f, r.h * r.h / content);
        const std::string tid = id + ".thumb", trid = id + ".track";
        // Track first, the thumb over it: a press on the thumb is the thumb's.
        const Interaction tr = ctx.interact(trid, track, true, false);
        if (tr.clicked) {  // a page toward the click
            const float thumb_y = r.y + (r.h - thumb_h) * (st.scroll / max_scroll);
            st.scroll += (ctx.mouse_y() < thumb_y ? -1.0f : 1.0f) * r.h * 0.9f;
        }
        const float thumb_y = r.y + (r.h - thumb_h) * (std::clamp(st.scroll, 0.0f, max_scroll) / max_scroll);
        const Rect thumb{track.x + 2, thumb_y, bar_w - 4, thumb_h};
        const Interaction th = ctx.interact(tid, thumb, true, true);
        if (ctx.pressed_now(tid)) st.anchor = st.scroll;
        if (ctx.dragging(tid)) st.scroll = st.anchor + (ctx.mouse_y() - ctx.press_y()) * max_scroll / std::max(1.0f, r.h - thumb_h);
        if (th.focused && ctx.focus().visible()) {
            if (ctx.key(Key::Up)) st.scroll -= step;
            if (ctx.key(Key::Down)) st.scroll += step;
            if (ctx.key(Key::PageUp)) st.scroll -= r.h * 0.9f;
            if (ctx.key(Key::PageDown)) st.scroll += r.h * 0.9f;
            if (ctx.key(Key::Home)) st.scroll = 0;
            if (ctx.key(Key::End)) st.scroll = max_scroll;
        }
        ctx.tooltip(tid, TooltipContent{{}, "Trascina, oppure usa le frecce, PagSu, PagGiù, Inizio e Fine quando è selezionata.", {}, {}, {}});
    }
    // A focused element inside comes into view.
    if (const auto f = ctx.focused_in(id)) {
        if (f->y < r.y) st.scroll -= r.y - f->y;
        else if (f->y + f->h > r.y + r.h) st.scroll += f->y + f->h - (r.y + r.h);
    }
    st.scroll = std::clamp(st.scroll, 0.0f, max_scroll);
    ctx.push_clip(r);
    ctx.begin_container(id);
    return Scroll{id, Rect{r.x, r.y, bar ? scroll_view_width(r.w) : r.w, r.h}, st.scroll, content};
}

void end_scroll(Context& ctx, const Scroll& s) {
    ctx.end_container();
    ctx.pop_clip();
    const float max_scroll = std::max(0.0f, s.content - s.view.h);
    if (max_scroll <= 0) return;
    const float bar_w = 12.0f;
    const float x = s.view.x + s.view.w + 4.0f;
    const std::string tid = s.id + ".thumb";
    const bool hot = ctx.hovered() == tid || ctx.dragging(tid);
    ctx.fill(Rect{x + bar_w * 0.5f - 1, s.view.y, 2, s.view.h}, col(ctx, "line.subtle"), 1.0f);
    const float thumb_h = std::max(28.0f, s.view.h * s.view.h / s.content);
    const float thumb_y = s.view.y + (s.view.h - thumb_h) * (s.offset / max_scroll);
    const float tw = hot ? 8.0f : 6.0f;
    ctx.fill(Rect{x + (bar_w - tw) * 0.5f, thumb_y, tw, thumb_h}, col(ctx, hot ? "text.gold" : "accent.gold"), tw * 0.5f);
    focus_ring(ctx, tid, Rect{x + 2, thumb_y, bar_w - 4, thumb_h});
}

void list(Context& ctx, const std::string& id, const Rect& r, int count, float row_h, const std::function<void(int, const Rect&)>& draw_row) {
    if (row_h <= 0) return;
    const Scroll s = begin_scroll(ctx, id, r, row_h * static_cast<float>(std::max(0, count)), row_h * 3.0f);
    // Only the rows in view, plus one beyond each edge (clipped: not visible, not clickable) so that Tab can reach
    // it and the view follows the focus: the cost does not grow with the count.
    for (int i = std::max(0, static_cast<int>(std::floor(s.offset / row_h)) - 1); i < count; ++i) {
        const float y = s.view.y + static_cast<float>(i) * row_h - s.offset;
        if (y >= s.view.y + s.view.h + row_h) break;
        draw_row(i, Rect{s.view.x, y, s.view.w, row_h});
    }
    end_scroll(ctx, s);
}

// ---------------------------------------------------------------- modal

ConfirmResult confirm(Context& ctx, const std::string& id, const std::string& title, const std::string& body, const std::string& confirm_label,
                      const std::string& cancel_label, bool danger, const std::string& extra_label) {
    const Rect vp = ctx.viewport();
    const float pad = tok(ctx, "space.6"), gap = tok(ctx, "space.4");
    const float tsz = tok(ctx, "font.xl"), bsz = tok(ctx, "font.md"), ch = tok(ctx, "control.standard");
    // As wide as the text wants, between a minimum and a maximum; the buttons always fit side by side.
    const int count = extra_label.empty() ? 2 : 3;
    const float widest = std::max({ctx.text_width(Face::UiBold, bsz, confirm_label), ctx.text_width(Face::UiBold, bsz, cancel_label), ctx.text_width(Face::UiBold, bsz, extra_label)});
    const float buttons_w = (widest + tok(ctx, "space.3") * 2) * static_cast<float>(count) + gap * static_cast<float>(count - 1);
    // Phase 4.9B: three long answers widen the window past 600 (within the screen) instead of being cut.
    const float min_w = 360.0f, max_w = std::min(std::max(600.0f, buttons_w + pad * 2), vp.w - tok(ctx, "space.8") * 2);
    const float natural = std::max({ctx.text_width(Face::Historic, tsz, title), ctx.text_width(Face::Ui, bsz, body) * 0.55f, buttons_w});
    const float w = std::clamp(natural + pad * 2, std::min(min_w, max_w), max_w);
    const TextStyle body_style = text_style(ctx, Face::Ui, "font.md", "text.primary");
    const float title_h = ctx.line_height(Face::Historic, tsz, "title") + tok(ctx, "space.1");
    const float body_h = paragraph_height(ctx, w - pad * 2, body, body_style);
    const float chrome = pad + title_h + tok(ctx, "space.3") + gap + ch + pad;
    const float max_h = vp.h - tok(ctx, "space.8") * 2;
    const float h = std::min(chrome + body_h, max_h);
    const Rect box = centered(vp, Size{w, h});
    const std::string cancel_id = id + ".cancel", confirm_id = id + ".confirm";
    ctx.begin_modal(id, box, cancel_id);  // the safe answer is the default
    Rect inner = inset(box, Insets::all(pad));
    label(ctx, take_top(inner, title_h, tok(ctx, "space.3")), title, TextStyle{Face::Historic, tsz, col(ctx, "text.gold"), Align::Start, false});
    const Rect actions = take_bottom(inner, ch, gap);
    if (body_h > inner.h + 0.5f) {  // a long body scrolls inside the window (phase 2.14: not for a rounding of the same height)
        const Scroll s = begin_scroll(ctx, id + ".body", inner, body_h);
        (void)paragraph(ctx, Rect{s.view.x, s.view.y - s.offset, s.view.w, body_h}, body, body_style);
        end_scroll(ctx, s);
    } else {
        (void)paragraph(ctx, inner, body, body_style);
    }
    const float bw = (actions.w - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
    ConfirmResult result = ConfirmResult::None;
    if (button(ctx, cancel_id, cancel_label, Rect{actions.x, actions.y, bw, ch}, ButtonOptions::of(ButtonStyle::Secondary))) result = ConfirmResult::Cancel;
    if (count == 3 && button(ctx, id + ".extra", extra_label, Rect{actions.x + bw + gap, actions.y, bw, ch}, ButtonOptions::of(ButtonStyle::Secondary)))
        result = ConfirmResult::Extra;
    ButtonOptions yes = ButtonOptions::of(danger ? ButtonStyle::Danger : ButtonStyle::Primary);
    yes.cue = nullptr;  // phase 2.14: the confirmation has its own sound
    if (button(ctx, confirm_id, confirm_label, Rect{actions.x + (bw + gap) * static_cast<float>(count - 1), actions.y, bw, ch}, yes)) {
        result = ConfirmResult::Confirm;
        ctx.cue("ui.confirm");
    }
    if (result == ConfirmResult::None && ctx.escape_for(id)) result = ConfirmResult::Cancel;
    ctx.end_modal();
    return result;
}

// ---------------------------------------------------------------- values

bool slider(Context& ctx, const std::string& id, const Rect& r, float& value, float min, float max, float step) {
    const Interaction in = ctx.interact(id, r);
    const float before = value;
    const float range = std::max(1e-6f, max - min);
    const auto snap = [&](float v) {
        if (step > 0) v = min + std::round((v - min) / step) * step;
        return std::clamp(v, min, max);
    };
    const float knob = 16.0f;
    const float left = r.x + knob * 0.5f, width = std::max(1.0f, r.w - knob);
    if (in.pressed) value = snap(min + (ctx.mouse_x() - left) / width * range);
    if (in.focused && ctx.focus().visible()) {
        const float s = step > 0 ? step : range / 20.0f;
        if (ctx.key(Key::Left) || ctx.key(Key::Down)) value = snap(value - s);
        if (ctx.key(Key::Right) || ctx.key(Key::Up)) value = snap(value + s);
        if (ctx.key(Key::Home)) value = min;
        if (ctx.key(Key::End)) value = max;
    }
    value = std::clamp(value, min, max);
    const float t = (value - min) / range, cy = r.y + r.h * 0.5f;
    ctx.fill(Rect{left, cy - 2.0f, width, 4.0f}, col(ctx, "line.subtle"), 2.0f);
    ctx.fill(Rect{left, cy - 2.0f, width * t, 4.0f}, col(ctx, "accent.gold"), 2.0f);
    const Rect k{left + width * t - knob * 0.5f, cy - knob * 0.5f, knob, knob};
    ctx.fill(k, col(ctx, in.hovered || in.pressed ? "button.gold.hover" : "button.gold"), knob * 0.5f);
    ctx.frame(k, tok(ctx, "border.hairline"), col(ctx, "ink.document", 0.6f), knob * 0.5f);
    focus_ring(ctx, id, k);
    return value != before;
}

bool number_input(Context& ctx, const std::string& id, const Rect& r, int& value, int min, int max, int step) {
    const int before = value;
    const float side = r.h;
    ButtonOptions minus = ButtonOptions::of(ButtonStyle::Secondary), plus = ButtonOptions::of(ButtonStyle::Secondary);
    minus.enabled = value > min;
    minus.reason = "Già al minimo";
    plus.enabled = value < max;
    plus.reason = "Già al massimo";
    if (icon_button(ctx, id + ".minus", "value.decrease", Rect{r.x, r.y, side, side}, minus)) value -= step;
    if (icon_button(ctx, id + ".plus", "value.increase", Rect{r.x + r.w - side, r.y, side, side}, plus)) value += step;
    const Rect field{r.x + side + 4.0f, r.y, std::max(0.0f, r.w - side * 2 - 8.0f), r.h};
    const Interaction in = ctx.interact(id, field);
    if (in.focused && ctx.focus().visible()) {
        if (ctx.key(Key::Up) || ctx.key(Key::Right)) value += step;
        if (ctx.key(Key::Down) || ctx.key(Key::Left)) value -= step;
        if (ctx.key(Key::Home)) value = min;
        if (ctx.key(Key::End)) value = max;
    }
    value = std::clamp(value, min, max);
    ctx.fill(field, col(ctx, "surface.sunken"), tok(ctx, "radius.control"));
    ctx.frame(field, tok(ctx, "border.hairline"), col(ctx, "line.subtle"), tok(ctx, "radius.control"));
    label(ctx, field, std::to_string(value), TextStyle{Face::UiBold, tok(ctx, "font.md"), col(ctx, "text.primary"), Align::Center, true});
    focus_ring(ctx, id, field);
    return value != before;
}

namespace {
std::size_t utf8_count(const std::string& s) {
    std::size_t n = 0;
    for (const char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80 ? 1 : 0;
    return n;
}
bool continuation(const std::string& s, std::size_t i) { return i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80; }
std::size_t prev_char(const std::string& s, std::size_t i) {
    if (i == 0) return 0;
    --i;
    while (i > 0 && continuation(s, i)) --i;
    return i;
}
std::size_t next_char(const std::string& s, std::size_t i) {
    if (i >= s.size()) return s.size();
    ++i;
    while (continuation(s, i)) ++i;
    return i;
}
// Whole characters of `text`, without control characters (a line break becomes a space), as many as `room` allows.
std::string clean_insert(const std::string& text, std::size_t room) {
    std::string out;
    std::size_t count = 0;
    for (std::size_t i = 0; i < text.size() && count < room;) {
        const auto b = static_cast<unsigned char>(text[i]);
        const std::size_t n = b < 0x80 ? 1 : (b & 0xE0) == 0xC0 ? 2 : (b & 0xF0) == 0xE0 ? 3 : (b & 0xF8) == 0xF0 ? 4 : 1;
        std::string ch = text.substr(i, n);
        i += n;
        if (ch.size() != n) break;
        if (n == 1 && (b == '\n' || b == '\r' || b == '\t')) ch = " ";
        else if (n == 1 && (b < 0x20 || b == 0x7F)) continue;
        else if (n == 1 && b >= 0x80) continue;  // a stray byte, not a character
        out += ch;
        ++count;
    }
    return out;
}
}  // namespace

TextFieldResult text_field(Context& ctx, const std::string& id, const Rect& r, std::string& value, const TextFieldOptions& o) {
    TextFieldResult out;
    const Interaction in = ctx.interact(id, r, o.enabled, true);
    if (o.enabled) ctx.text_field_here(id);
    const bool editing = o.enabled && in.focused;
    // Phase 2.14: a caret that moves and a selection. Both are byte offsets on character boundaries, kept in the
    // field's state (value: the caret, anchor: the other end of the selection; equal when nothing is selected).
    WidgetState& st = ctx.state(id);
    std::size_t caret = std::min(static_cast<std::size_t>(std::max(0.0f, st.value)), value.size());
    std::size_t anchor = std::min(static_cast<std::size_t>(std::max(0.0f, st.anchor)), value.size());
    if (!st.open) caret = anchor = value.size();  // a field seen for the first time: the caret at the end
    st.open = true;
    const float size = tok(ctx, "font.md");
    const float pad = tok(ctx, "space.3");
    const Rect inner{r.x + pad, r.y, std::max(0.0f, r.w - pad * 2), r.h};
    if (editing) {
        const auto erase_selection = [&] {
            const std::size_t a = std::min(caret, anchor), b = std::max(caret, anchor);
            if (a == b) return false;
            value.erase(a, b - a);
            caret = anchor = a;
            out.changed = true;
            return true;
        };
        const auto insert = [&](const std::string& text) {
            (void)erase_selection();
            const std::size_t count = utf8_count(value);
            const std::string add = clean_insert(text, o.max_chars > count ? o.max_chars - count : 0);
            if (add.empty()) return;
            value.insert(caret, add);
            caret += add.size();
            anchor = caret;
            out.changed = true;
        };
        const bool shift = ctx.key_shift();
        // A click places the caret where it was pressed (a press with Shift extends the selection).
        if (ctx.pressed_now(id)) {
            std::size_t best = 0;
            float best_d = 1e9f;
            const float x = ctx.press_x() - inner.x + st.scroll;
            for (std::size_t i = 0;; i = next_char(value, i)) {
                const float d = std::fabs(ctx.text_width(Face::Ui, size, value.substr(0, i)) - x);
                if (d < best_d) best_d = d, best = i;
                if (i >= value.size()) break;
            }
            caret = best;
            if (!shift) anchor = caret;
        }
        if (ctx.key(Key::SelectAll)) anchor = 0, caret = value.size();
        if ((ctx.key(Key::Copy) || ctx.key(Key::Cut)) && caret != anchor && ctx.set_clipboard) {
            const std::size_t a = std::min(caret, anchor), b = std::max(caret, anchor);
            ctx.set_clipboard(value.substr(a, b - a));
            if (ctx.key(Key::Cut)) (void)erase_selection();
        }
        if (ctx.key(Key::Paste) && ctx.get_clipboard) insert(ctx.get_clipboard());
        if (!ctx.typed().empty()) insert(ctx.typed());
        if (ctx.key(Key::Backspace) && !erase_selection() && caret > 0) {
            const std::size_t p = prev_char(value, caret);
            value.erase(p, caret - p);
            caret = anchor = p;
            out.changed = true;
        }
        if (ctx.key(Key::Delete) && !erase_selection() && caret < value.size()) {
            value.erase(caret, next_char(value, caret) - caret);
            anchor = caret;
            out.changed = true;
        }
        const auto move = [&](std::size_t to) {
            if (!shift && caret != anchor && to != 0 && to != value.size()) {
                // Left/Right without Shift on a selection: the caret goes to that end of it.
                caret = anchor = ctx.key(Key::Left) ? std::min(caret, anchor) : std::max(caret, anchor);
                return;
            }
            caret = to;
            if (!shift) anchor = caret;
        };
        if (ctx.key(Key::Left)) move(prev_char(value, caret));
        if (ctx.key(Key::Right)) move(next_char(value, caret));
        if (ctx.key(Key::Home)) move(0);
        if (ctx.key(Key::End)) move(value.size());
        if (ctx.key(Key::Enter)) out.submitted = true;
    } else {
        anchor = caret;  // without the focus nothing stays selected
    }
    // The caret stays in view: the text scrolls by what it needs, never more.
    const float caret_x = ctx.text_width(Face::Ui, size, value.substr(0, caret));
    float scroll = st.scroll;
    if (caret_x - scroll > inner.w - 4.0f) scroll = caret_x - inner.w + 4.0f;
    if (caret_x - scroll < 0.0f) scroll = caret_x;
    scroll = std::max(0.0f, std::min(scroll, std::max(0.0f, ctx.text_width(Face::Ui, size, value) - inner.w + 4.0f)));
    st.value = static_cast<float>(caret), st.anchor = static_cast<float>(anchor), st.scroll = scroll;

    const float radius = tok(ctx, "radius.control");
    ctx.fill(r, col(ctx, o.enabled ? "surface.sunken" : "button.disabled"), radius);
    const char* edge = o.invalid ? "status.danger" : editing ? "accent.gold" : in.hovered ? "text.gold" : "line.subtle";
    ctx.frame(r, editing || o.invalid ? 2.0f : tok(ctx, "border.hairline"), col(ctx, edge), radius);
    const float base = ctx.centred_baseline(Face::Ui, size, r.y, r.h);
    if (value.empty() && !editing) {
        ctx.text(Face::Ui, size, ctx.ellipsize(Face::Ui, size, o.placeholder, inner.w), inner.x, base, col(ctx, "text.secondary"));
    } else {
        ctx.push_clip(inner);
        if (editing && caret != anchor) {  // the selection: a band behind the text, in the colour of selection
            const std::size_t a = std::min(caret, anchor), b = std::max(caret, anchor);
            const float x0 = ctx.text_width(Face::Ui, size, value.substr(0, a)) - scroll, x1 = ctx.text_width(Face::Ui, size, value.substr(0, b)) - scroll;
            ctx.fill(Rect{inner.x + x0, r.y + r.h * 0.18f, x1 - x0, r.h * 0.64f}, col(ctx, "surface.secondary"));
        }
        ctx.text(Face::Ui, size, value, inner.x - scroll, base, col(ctx, o.enabled ? "text.primary" : "text.disabled"));
        // The caret: steady while typing would hide it, blinking otherwise; always there with reduced motion.
        if (editing && (ctx.reduced_motion() || static_cast<long long>(ctx.now() * 2.0) % 2 == 0))
            ctx.fill(Rect{inner.x + caret_x - scroll, r.y + r.h * 0.2f, 2.0f, r.h * 0.6f}, col(ctx, "accent.gold"));
        ctx.pop_clip();
    }
    focus_ring(ctx, id, r);
    if (!o.enabled && !o.reason.empty()) {
        TooltipContent tip;
        tip.reason = o.reason;
        ctx.tooltip(id, std::move(tip));
    }
    return out;
}

bool toggle(Context& ctx, const std::string& id, const Rect& r, bool& value, bool enabled, const std::string& reason) {
    const bool before = value;
    const Interaction in = ctx.interact(id, r, enabled, true);
    if (in.triggered()) value = !value;
    // The switch: a track with the knob at the end that says the state; gold when on.
    const float th = std::min(20.0f, r.h - 2 * tok(ctx, "space.1")), tw = th * 1.8f, radius = tok(ctx, "radius.control");
    const Rect track{r.x, r.y + (r.h - th) * 0.5f, tw, th};
    const char* fill = !enabled ? "button.disabled" : value ? (in.hovered ? "button.gold.hover" : "button.gold") : "surface.sunken";
    ctx.fill(track, col(ctx, fill), radius);
    ctx.frame(track, tok(ctx, "border.hairline"), col(ctx, value && enabled ? "accent.gold" : in.hovered ? "text.gold" : "line.subtle"), radius);
    const float k = th - 6.0f;
    const Rect knob{value ? track.x + tw - k - 3.0f : track.x + 3.0f, track.y + 3.0f, k, k};
    ctx.fill(knob, col(ctx, !enabled ? "text.disabled" : value ? "ink.document" : "text.secondary"), radius);
    focus_ring(ctx, id, track);
    const float gap = tok(ctx, "space.3");
    label(ctx, Rect{track.x + tw + gap, r.y, std::max(0.0f, r.w - tw - gap), r.h}, value ? "Attivo" : "Disattivo",
          text_style(ctx, Face::Ui, "font.md", enabled ? "text.primary" : "text.disabled"));
    if (!enabled && !reason.empty()) {
        TooltipContent tip;
        tip.reason = reason;
        ctx.tooltip(id, std::move(tip));
    }
    return value != before;
}

bool choice(Context& ctx, const std::string& id, const Rect& r, const std::vector<std::string>& values, int& index, bool enabled,
            const std::string& reason) {
    const int before = index;
    const int last = static_cast<int>(values.size()) - 1;
    index = std::clamp(index, 0, std::max(0, last));
    const float side = r.h;
    ButtonOptions prev = ButtonOptions::of(ButtonStyle::Secondary), next = ButtonOptions::of(ButtonStyle::Secondary);
    prev.enabled = enabled && index > 0;
    prev.reason = enabled ? "È già il primo valore" : reason;
    next.enabled = enabled && index < last;
    next.reason = enabled ? "È già l'ultimo valore" : reason;
    if (icon_button(ctx, id + ".previous", "nav.previous", Rect{r.x, r.y, side, side}, prev)) --index;
    if (icon_button(ctx, id + ".next", "nav.next", Rect{r.x + r.w - side, r.y, side, side}, next)) ++index;
    const Rect field{r.x + side + 4.0f, r.y, std::max(0.0f, r.w - side * 2 - 8.0f), r.h};
    const Interaction in = ctx.interact(id, field, enabled, true);
    if (enabled && in.focused && ctx.focus().visible()) {
        if (ctx.key(Key::Left)) --index;
        if (ctx.key(Key::Right)) ++index;
        if (ctx.key(Key::Home)) index = 0;
        if (ctx.key(Key::End)) index = last;
    }
    index = std::clamp(index, 0, std::max(0, last));
    ctx.fill(field, col(ctx, "surface.sunken"), tok(ctx, "radius.control"));
    ctx.frame(field, tok(ctx, "border.hairline"), col(ctx, in.hovered && enabled ? "accent.gold" : "line.subtle"), tok(ctx, "radius.control"));
    const std::string shown = values.empty() ? std::string() : values[static_cast<std::size_t>(index)];
    label(ctx, field, shown, TextStyle{Face::UiBold, tok(ctx, "font.md"), col(ctx, enabled ? "text.primary" : "text.disabled"), Align::Center, true});
    focus_ring(ctx, id, field);
    if (!enabled && !reason.empty()) {
        TooltipContent tip;
        tip.reason = reason;
        ctx.tooltip(id, std::move(tip));
    }
    return index != before;
}

// ---------------------------------------------------------------- charts

void line_chart(Context& ctx, const Rect& r, const std::vector<ChartSeries>& series) {
    float lo = 0, hi = 0;
    bool any = false;
    for (const ChartSeries& s : series) {
        for (const float v : s.values) {
            lo = any ? std::min(lo, v) : v;
            hi = any ? std::max(hi, v) : v;
            any = true;
        }
    }
    if (!any) return;
    if (hi - lo < 1e-6f) hi = lo + 1.0f;
    const auto y_of = [&](float v) { return r.y + r.h - (v - lo) / (hi - lo) * r.h; };
    if (lo < 0 && hi > 0) ctx.fill(Rect{r.x, y_of(0) - 0.5f, r.w, 1.0f}, col(ctx, "line.subtle"));
    for (const ChartSeries& s : series) {
        const std::size_t n = s.values.size();
        if (n < 2) continue;
        const float dx = r.w / static_cast<float>(n - 1);
        for (std::size_t i = 0; i + 1 < n; ++i) {
            ctx.line(r.x + dx * static_cast<float>(i), y_of(s.values[i]), r.x + dx * static_cast<float>(i + 1), y_of(s.values[i + 1]), 2.0f, s.color);
        }
    }
}

void bar_chart(Context& ctx, const Rect& r, const std::vector<float>& values, Rgba positive, Rgba negative) {
    if (values.empty()) return;
    float lo = 0, hi = 0;
    for (const float v : values) lo = std::min(lo, v), hi = std::max(hi, v);
    if (hi - lo < 1e-6f) hi = lo + 1.0f;
    const auto y_of = [&](float v) { return r.y + r.h - (v - lo) / (hi - lo) * r.h; };
    const float slot = r.w / static_cast<float>(values.size()), bw = std::max(1.0f, slot * 0.7f), zero = y_of(0);
    for (std::size_t i = 0; i < values.size(); ++i) {
        const float y = y_of(values[i]);
        ctx.fill(Rect{r.x + slot * static_cast<float>(i) + (slot - bw) * 0.5f, std::min(y, zero), bw, std::fabs(zero - y)},
                 values[i] < 0 ? negative : positive);
    }
    ctx.fill(Rect{r.x, zero - 0.5f, r.w, 1.0f}, col(ctx, "line.subtle"));
}

}  // namespace aeternum::ui

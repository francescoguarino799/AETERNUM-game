#include "native/ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ui22::native {

const Ui::Hit* Ui::hit_at(float x, float y, bool scroll_only) const {
    const Hit* best = nullptr;
    for (const Hit& h : prev_) {  // later in the list and higher layer: on top
        if (!h.box.contains(x, y) || (scroll_only && !h.scroll)) continue;
        if (best == nullptr || static_cast<int>(h.layer) >= static_cast<int>(best->layer)) best = &h;
    }
    if (scroll_only && best != nullptr) {
        // A scroll area under a higher surface (a modal) does not scroll.
        for (const Hit& h : prev_)
            if (h.box.contains(x, y) && static_cast<int>(h.layer) > static_cast<int>(best->layer)) return nullptr;
    }
    return best;
}

bool Ui::handle(const SDL_Event& e, float ps) {
    const bool modal_open = std::any_of(prev_.begin(), prev_.end(), [](const Hit& h) { return h.layer == Layer::Modal; });
    switch (e.type) {
        case SDL_EVENT_MOUSE_MOTION:
            mx_ = e.motion.x * ps;
            my_ = e.motion.y * ps;
            return hit_at(mx_, my_) != nullptr;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            mx_ = e.button.x * ps;
            my_ = e.button.y * ps;
            const Hit* h = hit_at(mx_, my_);
            if (e.button.button == SDL_BUTTON_LEFT) pressed_on_ = h ? h->id : std::string();
            return h != nullptr;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            mx_ = e.button.x * ps;
            my_ = e.button.y * ps;
            const Hit* h = hit_at(mx_, my_);
            if (e.button.button != SDL_BUTTON_LEFT) return h != nullptr;
            released_on_ = h ? h->id : std::string();
            const bool taken = h != nullptr || !pressed_on_.empty();  // a press that began on the UI ends there
            released_ = true;
            return taken;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            const float x = e.wheel.mouse_x * ps, y = e.wheel.mouse_y * ps;
            if (const Hit* s = hit_at(x, y, true)) {
                wheel_on_ = s->id;
                wheel_ += e.wheel.y;
            }
            return hit_at(x, y) != nullptr;
        }
        case SDL_EVENT_KEY_DOWN:
            keys_.push_back(e.key.key);
            // Keys of a dialog stay with it; elsewhere the map's keys go on working.
            return modal_open && (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER || e.key.key == SDLK_ESCAPE || e.key.key == SDLK_TAB);
        default:
            return false;
    }
}

void Ui::begin(int width, int height, double now) {
    width_ = width;
    height_ = height;
    now_ = now;
    cmds_.clear();
    hits_.clear();
    focus_order_.clear();
    tips_.clear();
    r_.begin_overlay(width, height);
    const Hit* h = hit_at(mx_, my_);
    const std::string id = h ? h->id : std::string();
    if (id != hover_) { hover_ = id; hover_since_ = now; }
    if (key(SDLK_TAB) && !prev_focus_order_.empty()) {
        auto it = std::find(prev_focus_order_.begin(), prev_focus_order_.end(), focus_);
        focus_ = (it == prev_focus_order_.end() || std::next(it) == prev_focus_order_.end()) ? prev_focus_order_.front() : *std::next(it);
    }
}

void Ui::end() {
    // Tooltip of the element under the mouse, after a short hover, kept inside the window.
    tip_text_.clear();
    if (auto t = tips_.find(hover_); t != tips_.end() && !t->second.empty() && now_ - hover_since_ >= 0.35) {
        const float size = theme_.px("font.sm"), pad = theme_.px("space.2"), max_w = theme_.px(320.0f);
        const std::vector<std::string> lines = fonts_.wrap(Face::Ui, size, t->second, max_w);
        float w = 0;
        for (const std::string& l : lines) w = std::max(w, fonts_.measure(Face::Ui, size, l));
        const float lh = fonts_.line_height(Face::Ui, size);
        Box b{mx_ + theme_.px(14.0f), my_ + theme_.px(20.0f), w + pad * 2, lh * static_cast<float>(lines.size()) + pad * 2};
        if (b.x + b.w > width_) b.x = std::max(0.0f, mx_ - b.w - theme_.px(8.0f));
        if (b.y + b.h > height_) b.y = std::max(0.0f, my_ - b.h - theme_.px(8.0f));
        layer(Layer::Tooltip);
        rect(b, theme_.color("surface.primary"));
        border(b, 1.0f * theme_.scale, theme_.color("accent.gold"));
        float y = b.y + pad + fonts_.ascent(Face::Ui, size);
        for (const std::string& l : lines) { text(Face::Ui, size, l, b.x + pad, y, theme_.color("text.primary")); y += lh; }
        tip_box_ = b;
        tip_text_ = t->second;
    }
    for (const Layer l : {Layer::Hud, Layer::Panel, Layer::Overlay, Layer::Modal, Layer::Tooltip}) {
        for (const Cmd& c : cmds_[l]) {
            switch (c.kind) {
                case Cmd::Rect: r_.overlay_rect(c.b.x, c.b.y, c.b.w, c.b.h, c.c); break;
                case Cmd::Text: fonts_.draw(r_, c.face, c.size, c.s, c.b.x, c.b.y, c.c); break;
                case Cmd::Image: r_.overlay_image(c.tex, c.b.x, c.b.y, c.b.w, c.b.h); break;
                case Cmd::Tri: r_.overlay_triangle(c.tri[0], c.tri[1], c.tri[2], c.tri[3], c.tri[4], c.tri[5], c.c); break;
            }
        }
        r_.flush_overlay();  // a higher layer covers the text and images of the lower ones
    }
    r_.end_overlay();
    prev_ = hits_;
    prev_focus_order_ = focus_order_;
    if (!focus_.empty() && std::find(focus_order_.begin(), focus_order_.end(), focus_) == focus_order_.end()) focus_.clear();
    if (released_) { pressed_on_.clear(); released_on_.clear(); released_ = false; }
    wheel_ = 0;
    wheel_on_.clear();
    keys_.clear();
}

void Ui::rect(Box b, render::Rgba c) { cmds_[layer_].push_back({Cmd::Rect, b, c}); }
void Ui::border(Box b, float w, render::Rgba c) {
    rect({b.x, b.y, b.w, w}, c);
    rect({b.x, b.y + b.h - w, b.w, w}, c);
    rect({b.x, b.y, w, b.h}, c);
    rect({b.x + b.w - w, b.y, w, b.h}, c);
}
void Ui::text(Face f, float size, const std::string& s, float x, float baseline, render::Rgba c) {
    Cmd cmd{Cmd::Text, {x, baseline, 0, 0}, c};
    cmd.face = f;
    cmd.size = size;
    cmd.s = s;
    cmds_[layer_].push_back(std::move(cmd));
}
void Ui::image(gl::GLuint t, Box b) {
    Cmd cmd{Cmd::Image, b, {}};
    cmd.tex = t;
    cmds_[layer_].push_back(cmd);
}
void Ui::triangle(float x0, float y0, float x1, float y1, float x2, float y2, render::Rgba c) {
    Cmd cmd{Cmd::Tri, {}, c};
    const float t[6] = {x0, y0, x1, y1, x2, y2};
    std::copy(std::begin(t), std::end(t), cmd.tri);
    cmds_[layer_].push_back(cmd);
}
void Ui::hit(const std::string& id, Box b, bool scroll) { hits_.push_back({id, b, layer_, scroll}); }
void Ui::block(const std::string& id, Box b) { hit(id, b); }
void Ui::tooltip(const std::string& id, const std::string& t) { tips_[id] = t; }
void Ui::focusable(const std::string& id) { focus_order_.push_back(id); }
bool Ui::key(SDL_Keycode k) const { return std::find(keys_.begin(), keys_.end(), k) != keys_.end(); }

std::optional<Box> Ui::box(const std::string& id) const {
    for (const Hit& h : prev_) if (h.id == id) return h.box;
    return std::nullopt;
}
bool Ui::tooltip_shown(Box& b, std::string& t) const {
    if (tip_text_.empty()) return false;
    b = tip_box_;
    t = tip_text_;
    return true;
}

bool Ui::button(const std::string& id, const std::string& label, Box b, Style style, bool enabled, const std::string& reason) {
    hit(id, b);
    const bool hovered = hover_ == id, pressed = pressed_on_ == id && !released_;
    std::string bg, fg = "text.primary";
    switch (style) {
        case Style::Primary: bg = pressed ? "button.gold.pressed" : hovered ? "button.gold.hover" : "button.gold"; fg = pressed ? "text.primary" : "ink.document"; break;
        case Style::Secondary: bg = hovered ? "button.secondary.hover" : "button.secondary"; break;
        case Style::Danger: bg = hovered ? "button.danger.hover" : "button.danger"; break;
        case Style::Quiet: bg = hovered ? "surface.raised" : ""; fg = hovered ? "text.primary" : "text.secondary"; break;
    }
    if (!enabled) { bg = "button.disabled"; fg = "text.disabled"; }
    if (!bg.empty()) rect(b, theme_.color(bg));
    if (style == Style::Secondary && enabled) border(b, 1.0f * theme_.scale, theme_.color("accent.gold"));
    if (focus_ == id) border({b.x - 3 * theme_.scale, b.y - 3 * theme_.scale, b.w + 6 * theme_.scale, b.h + 6 * theme_.scale}, theme_.px("border.focus"), theme_.color("focus.ring"));
    const float size = b.h >= theme_.px("control.standard") - 1 ? theme_.px("font.md") : theme_.px("font.sm");
    const float pad = b.h < theme_.px("control.standard") - 1 ? theme_.px("space.1") : theme_.px("space.3");  // compact buttons: icon-like labels
    const std::string shown = fonts_.ellipsize(Face::UiBold, size, label, b.w - pad * 2);
    const float tw = fonts_.measure(Face::UiBold, size, shown);
    text(Face::UiBold, size, shown, b.x + (b.w - tw) * 0.5f, b.y + b.h * 0.5f + fonts_.ascent(Face::UiBold, size) * 0.36f, theme_.color(fg));
    if (!enabled && !reason.empty()) tooltip(id, reason);
    else if (shown != label) tooltip(id, label);  // a cut label shows the whole text on hover
    const bool clicked = released_ && released_on_ == id && pressed_on_ == id;
    const bool by_key = focus_ == id && (key(SDLK_RETURN) || key(SDLK_KP_ENTER));
    return enabled && (clicked || by_key);
}

int Ui::tab_bar(const std::string& id, const std::vector<std::string>& labels, int active, Box b, const std::string& more_label) {
    const float size = theme_.px("font.sm"), pad = theme_.px("space.4");
    rect(b, theme_.color("surface.secondary"));
    std::vector<float> w;
    for (const std::string& l : labels) w.push_back(fonts_.measure(Face::UiBold, size, l) + pad * 2);
    float total = 0;
    for (float x : w) total += x;
    int inline_count = static_cast<int>(labels.size());
    const float more_w = fonts_.measure(Face::UiBold, size, more_label) + pad * 2 + theme_.px(12.0f);
    if (std::getenv("UI22_DEBUG")) { std::fprintf(stderr, "native tabs: avail %.1f total %.1f:", b.w, total); for (float v : w) std::fprintf(stderr, " %.1f", v); std::fprintf(stderr, "\n"); }
    if (total > b.w) {  // keep the tabs that fit with room for "more", in order
        float used = 0;
        inline_count = 0;
        while (inline_count < static_cast<int>(labels.size()) && used + w[inline_count] <= b.w - more_w) used += w[inline_count++];
    }
    tabs_inline = inline_count;
    tabs_overflow = static_cast<int>(labels.size()) - inline_count;
    int clicked = -1;
    float x = b.x;
    for (int i = 0; i < inline_count; ++i) {
        const std::string tid = id + "." + std::to_string(i);
        const Box t{x, b.y, w[i], b.h};
        hit(tid, t);
        const bool on = i == active, hovered = hover_ == tid;
        if (hovered && !on) rect(t, theme_.color("button.secondary.hover"));
        if (on) rect({t.x, t.y + t.h - theme_.px("border.focus"), t.w, theme_.px("border.focus")}, theme_.color("accent.gold"));
        text(Face::UiBold, size, labels[i], t.x + pad, t.y + t.h * 0.5f + fonts_.ascent(Face::UiBold, size) * 0.36f, theme_.color(on ? "text.primary" : "text.secondary"));
        if (released_ && released_on_ == tid && pressed_on_ == tid) clicked = i;
        x += w[i];
    }
    const std::string mid = id + ".more";
    if (tabs_overflow > 0) {
        const bool active_hidden = active >= inline_count;
        const Box m{b.x + b.w - more_w, b.y, more_w, b.h};
        hit(mid, m);
        if (hover_ == mid || open_menu_ == id) rect(m, theme_.color("button.secondary.hover"));
        if (active_hidden) rect({m.x, m.y + m.h - theme_.px("border.focus"), m.w, theme_.px("border.focus")}, theme_.color("accent.gold"));
        text(Face::UiBold, size, more_label, m.x + pad, m.y + m.h * 0.5f + fonts_.ascent(Face::UiBold, size) * 0.36f, theme_.color(active_hidden ? "text.primary" : "text.secondary"));
        const float tx = m.x + m.w - pad - theme_.px(8.0f), ty = m.y + m.h * 0.5f - theme_.px(2.0f);
        triangle(tx, ty, tx + theme_.px(8.0f), ty, tx + theme_.px(4.0f), ty + theme_.px(5.0f), theme_.color("text.secondary"));
        if (released_ && released_on_ == mid && pressed_on_ == mid) open_menu_ = open_menu_ == id ? std::string() : id;
        if (open_menu_ == id) {
            const Layer was = layer_;
            layer(Layer::Overlay);
            const float row = theme_.px("control.standard");
            float menu_w = 0;
            for (int i = inline_count; i < static_cast<int>(labels.size()); ++i) menu_w = std::max(menu_w, w[i] + pad);
            const Box menu{b.x + b.w - menu_w, b.y + b.h, menu_w, row * static_cast<float>(tabs_overflow)};
            rect(menu, theme_.color("surface.primary"));
            border(menu, 1.0f * theme_.scale, theme_.color("accent.gold"));
            for (int i = inline_count; i < static_cast<int>(labels.size()); ++i) {
                const std::string tid = id + "." + std::to_string(i);
                const Box rb{menu.x, menu.y + row * static_cast<float>(i - inline_count), menu.w, row};
                hit(tid, rb);
                if (hover_ == tid) rect(rb, theme_.color("button.secondary.hover"));
                text(Face::UiBold, size, labels[i], rb.x + pad, rb.y + rb.h * 0.5f + fonts_.ascent(Face::UiBold, size) * 0.36f, theme_.color(i == active ? "text.gold" : "text.primary"));
                if (released_ && released_on_ == tid && pressed_on_ == tid) { clicked = i; open_menu_.clear(); }
            }
            layer(was);
        }
    } else if (open_menu_ == id) open_menu_.clear();
    if (released_ && open_menu_ == id && released_on_.rfind(id, 0) != 0) open_menu_.clear();  // a click elsewhere closes the menu
    return clicked;
}

void Ui::scroll_list(const std::string& id, Box b, int count, float row_h, float& scroll, const std::function<void(int, Box)>& draw_row) {
    hit(id, b, true);
    const float content = row_h * static_cast<float>(count), max_scroll = std::max(0.0f, content - b.h);
    if (wheel_on_ == id) scroll -= wheel_ * row_h * 3.0f;
    scroll = std::clamp(scroll, 0.0f, max_scroll);
    // No scissor in the overlay of the game's renderer: only whole rows are drawn (phase 2.2b adds clipping).
    const int first = static_cast<int>(std::ceil(scroll / row_h));
    for (int i = first; i < count; ++i) {
        const float y = b.y + static_cast<float>(i) * row_h - scroll;
        if (y + row_h > b.y + b.h + 0.5f) break;
        draw_row(i, Box{b.x, y, b.w - theme_.px(10.0f), row_h});
    }
    if (max_scroll > 0) {
        const float track_x = b.x + b.w - theme_.px(4.0f);
        rect({track_x, b.y, theme_.px(2.0f), b.h}, theme_.color("line.subtle"));
        const float thumb_h = std::max(theme_.px(24.0f), b.h * b.h / content);
        const float thumb_y = b.y + (b.h - thumb_h) * (scroll / max_scroll);
        rect({track_x - theme_.px(1.0f), thumb_y, theme_.px(4.0f), thumb_h}, theme_.color("accent.gold"));
    }
}

}  // namespace ui22::native

#include "ui/context.hpp"

#include <algorithm>
#include <cmath>

namespace aeternum::ui {

// ---------------------------------------------------------------- state, overlays, focus, routing

void UiStateStore::forget(std::string_view prefix) {
    std::erase_if(states_, [&](const auto& kv) { return std::string_view(kv.first).starts_with(prefix); });
}

bool OverlayStack::was_open(const std::string& id) const { return std::find(previous_.begin(), previous_.end(), id) != previous_.end(); }

void FocusManager::begin_frame() { order_.clear(); }

void FocusManager::end_frame() {
    previous_ = order_;
    // An element that is no longer there cannot keep the focus.
    if (!focused_.empty() && std::none_of(order_.begin(), order_.end(), [&](const Entry& e) { return e.id == focused_; })) clear();
}

void FocusManager::next(bool backwards) {
    if (previous_.empty()) return;
    int scope = 0;
    for (const Entry& e : previous_) scope = std::max(scope, e.scope);
    std::vector<const std::string*> ids;
    for (const Entry& e : previous_) {
        if (e.scope == scope) ids.push_back(&e.id);
    }
    const auto it = std::find_if(ids.begin(), ids.end(), [&](const std::string* id) { return *id == focused_; });
    const auto n = static_cast<std::ptrdiff_t>(ids.size());
    std::ptrdiff_t i = 0;
    if (it == ids.end()) i = backwards ? n - 1 : 0;
    else i = ((it - ids.begin()) + (backwards ? n - 1 : 1)) % n;
    set(*ids[static_cast<std::size_t>(i)], true);
}

void FocusManager::restore() {
    if (saved_.empty()) return;
    focused_ = saved_.back();
    saved_.pop_back();
    visible_ = false;  // given back quietly: the mouse closed the window, or Esc did
}

const Hit* InputRouter::at(float x, float y) const {
    const Hit* best = nullptr;
    for (const Hit& h : previous_) {  // equal layers: what was drawn last is on top
        if (h.rect.contains(x, y) && (best == nullptr || static_cast<int>(h.layer) >= static_cast<int>(best->layer))) best = &h;
    }
    return best;
}

const Hit* InputRouter::scroll_at(float x, float y) const {
    const Hit* best = nullptr;
    for (const Hit& h : previous_) {
        if (h.scroll && h.rect.contains(x, y) && (best == nullptr || static_cast<int>(h.layer) >= static_cast<int>(best->layer))) best = &h;
    }
    if (best == nullptr) return nullptr;
    for (const Hit& h : previous_) {  // a scroll area under a higher surface (a modal, a menu) does not scroll
        if (h.rect.contains(x, y) && static_cast<int>(h.layer) > static_cast<int>(best->layer)) return nullptr;
    }
    return best;
}

const Hit* InputRouter::find(std::string_view id) const {
    for (const Hit& h : previous_) {
        if (h.id == id) return &h;
    }
    return nullptr;
}

// ---------------------------------------------------------------- layers

void LayerStack::clear() {
    for (auto& c : commands_) c.clear();
    for (auto& c : clips_) c.clear();
    current_ = Layer::Hud;
}

void LayerStack::push_clip(const Rect& r, const Rect& viewport) {
    const Rect c = intersect(clip(viewport), r);
    clips_[index()].push_back(c);
    Command cmd{Command::Kind::PushClip};
    cmd.rect = c;
    queue(std::move(cmd));
}

void LayerStack::pop_clip() {
    auto& stack = clips_[index()];
    if (stack.empty()) return;
    stack.pop_back();
    queue(Command{Command::Kind::PopClip});
}

Rect LayerStack::clip(const Rect& viewport) const {
    const auto& stack = clips_[index()];
    return stack.empty() ? viewport : stack.back();
}

void LayerStack::replay(Canvas& canvas) const {
    for (int l = 0; l < kLayerCount; ++l) replay_one(canvas, l);
}

void LayerStack::replay_now(Canvas& canvas, Layer layer) {
    const int l = static_cast<int>(layer) - 1;
    replay_one(canvas, l);
    commands_[l].clear();
}

void LayerStack::replay_one(Canvas& canvas, int l) const {
    int depth = 0;
    for (const Command& c : commands_[l]) {
        switch (c.kind) {
            case Command::Kind::Rect: canvas.rect(c.rect, c.color, c.radius); break;
            case Command::Kind::Frame: canvas.frame(c.rect, c.width, c.color, c.radius); break;
            case Command::Kind::Line: canvas.line(c.pts[0], c.pts[1], c.pts[2], c.pts[3], c.width, c.color); break;
            case Command::Kind::Triangle: canvas.triangle(c.pts[0], c.pts[1], c.pts[2], c.pts[3], c.pts[4], c.pts[5], c.color); break;
            case Command::Kind::Text: canvas.text(c.face, c.size, c.text, c.rect.x, c.rect.y, c.color, c.tabular); break;
            case Command::Kind::Image: canvas.image(c.texture, c.rect, c.uv, c.width, c.color); break;
            case Command::Kind::PushClip:
                canvas.push_clip(c.rect);
                ++depth;
                break;
            case Command::Kind::PopClip:
                if (depth > 0) {
                    canvas.pop_clip();
                    --depth;
                }
                break;
            case Command::Kind::Flush: canvas.flush(); break;  // what follows covers what came before (a modal over a modal)
        }
    }
    for (; depth > 0; --depth) canvas.pop_clip();  // a missing pop never leaks into the next layer
    if (!commands_[l].empty()) canvas.flush();     // the layer above covers this one
}

// ---------------------------------------------------------------- frame

bool Context::handle(const Event& e) {
    const float x = e.x / scale_, y = e.y / scale_;
    switch (e.type) {
        case Event::Type::MouseMove:
            mx_ = x, my_ = y;
            keyboard_last_ = false;  // the mouse again: its tooltips win (phase 2.8)
            return router_.at(x, y) != nullptr || (down_ && !pressed_on_.empty());  // a drag stays with its element
        case Event::Type::MouseDown: {
            mx_ = x, my_ = y;
            const Hit* h = router_.at(x, y);
            if (e.button != MouseButton::Left) return h != nullptr;
            pressed_on_ = h != nullptr ? h->id : std::string();
            pressed_new_ = h != nullptr;
            press_x_ = x, press_y_ = y;
            down_ = true;
            if (h != nullptr && h->focusable) focus_.set(h->id, false);
            else if (h == nullptr) focus_.clear();  // a click on the map leaves the interface
            return h != nullptr;
        }
        case Event::Type::MouseUp: {
            mx_ = x, my_ = y;
            const Hit* h = router_.at(x, y);
            if (e.button != MouseButton::Left) return h != nullptr;
            click_from_ = pressed_on_;
            click_to_ = h != nullptr ? h->id : std::string();
            released_ = true;
            down_ = false;
            return h != nullptr || !pressed_on_.empty();  // a press that began on the interface ends there
        }
        case Event::Type::Wheel: {
            if (const Hit* s = router_.scroll_at(x, y)) {
                if (wheel_target_ != s->id) wheel_ = 0;
                wheel_target_ = s->id;
                wheel_ += e.wheel;
            }
            return router_.at(x, y) != nullptr;
        }
        case Event::Type::TextInput:
            if (!text_input_active()) return false;
            typed_ += e.text;
            return true;
        case Event::Type::KeyDown: {
            // A key the interface takes is seen by the components in the next frame; one it leaves to the game is not.
            const bool taken = take_key(e);
            if (taken) {
                keys_.push_back(e.key);
                shift_ = e.shift;
            }
            return taken;
        }
    }
    return false;
}

bool Context::take_key(const Event& e) {
    const bool modal = overlays_.any();
    // A text field with the focus keeps the keys of writing: none of them reaches the game's shortcuts.
    if (text_input_active()) {
        switch (e.key) {
            case Key::None:
            case Key::Space:
            case Key::Backspace:
            case Key::Delete:
            case Key::Enter:
            case Key::Left:
            case Key::Right:
            case Key::Home:
            case Key::End:
            case Key::SelectAll:
            case Key::Copy:
            case Key::Cut:
            case Key::Paste: return true;
            default: break;
        }
    }
    if (e.key == Key::SelectAll || e.key == Key::Copy || e.key == Key::Cut || e.key == Key::Paste) return false;  // the game's chords
    switch (e.key) {
        case Key::Escape:  // the topmost thing closes (rule 6)
            if (!open_menu_.empty()) {
                open_menu_.clear();
                return true;
            }
            if (modal) {
                escape_ = true;
                return true;
            }
            if (focus_.visible()) {
                focus_.clear();
                return true;
            }
            return false;
        case Key::Tab:
            if (focus_.order_size() == 0) return modal;
            focus_.next(e.shift);
            keyboard_last_ = true;  // the focused element's tooltip, even with the cursor resting on another
            return true;
        case Key::None:  // any other key: the game's, unless a modal is open
            return modal;
        default:  // Enter, Space, arrows, Home, End, pages: the focused element's while the focus is shown
            return modal || focus_.visible();
    }
}

void Context::begin_frame(float width_px, float height_px, float scale, double now) {
    scale_ = std::max(0.1f, scale);
    viewport_ = Rect{0, 0, width_px / scale_, height_px / scale_};
    dt_ = static_cast<float>(std::clamp(now - now_, 0.0, 0.1));
    now_ = now;
    layers_.clear();
    modal_counter_ = 0;
    modal_scopes_.clear();
    shown_since_.swap(shown_now_);  // the surfaces of the last frame; one not drawn now is new when it comes back
    shown_now_.clear();
    tips_.clear();
    tip_shown_.reset();
    modal_layers_.clear();
    modals_begun_ = 0;
    cursor_tip_.reset();
    containers_.clear();
    router_.begin_frame();
    focus_.begin_frame();
    overlays_.begin_frame();
    const Hit* h = router_.at(mx_, my_);
    const std::string id = h != nullptr ? h->id : std::string();
    if (id != hover_) {
        hover_ = id;
        hover_since_ = now;
    }
}

void Context::end_frame(Canvas& canvas) {
    draw_tooltip();
    layers_.replay(canvas);
    router_.end_frame();
    {  // a modal that closed gives the focus back
        const auto before = overlays_.open();
        overlays_.end_frame();
        for (const std::string& id : before) {
            if (!overlays_.was_open(id)) focus_.restore();
        }
    }
    focus_.end_frame();
    if (released_) {
        if (!open_menu_.empty() && !std::string_view(click_to_).starts_with(open_menu_)) open_menu_.clear();  // a click elsewhere
        if (!down_) pressed_on_.clear();  // a new press since the release keeps its element
        click_from_.clear();
        click_to_.clear();
        released_ = false;
    }
    pressed_new_ = false;
    wheel_ = 0;
    wheel_target_.clear();
    keys_.clear();
    typed_.clear();
    text_fields_shown_.swap(text_fields_);
    text_fields_.clear();
    escape_ = false;
}

// ---------------------------------------------------------------- drawing

void Context::fill(const Rect& r, Rgba color, float radius) {
    if (r.empty() || color.a == 0) return;
    Command c{Command::Kind::Rect};
    c.rect = r, c.color = color, c.radius = radius;
    layers_.queue(std::move(c));
}

void Context::frame(const Rect& r, float width, Rgba color, float radius) {
    if (r.empty() || color.a == 0) return;
    Command c{Command::Kind::Frame};
    c.rect = r, c.color = color, c.radius = radius, c.width = width;
    layers_.queue(std::move(c));
}

void Context::line(float x0, float y0, float x1, float y1, float width, Rgba color) {
    Command c{Command::Kind::Line};
    c.pts[0] = x0, c.pts[1] = y0, c.pts[2] = x1, c.pts[3] = y1;
    c.width = width, c.color = color;
    layers_.queue(std::move(c));
}

void Context::triangle(float x0, float y0, float x1, float y1, float x2, float y2, Rgba color) {
    Command c{Command::Kind::Triangle};
    const float p[6] = {x0, y0, x1, y1, x2, y2};
    std::copy(std::begin(p), std::end(p), c.pts);
    c.color = color;
    layers_.queue(std::move(c));
}

void Context::text(Face face, float size, const std::string& s, float x, float baseline, Rgba color, bool tabular) {
    if (s.empty()) return;
    Command c{Command::Kind::Text};
    c.rect = Rect{x, baseline, 0, 0};
    c.face = face, c.size = size, c.text = s, c.color = color, c.tabular = tabular;
    layers_.queue(std::move(c));
}

void Context::image(gl::GLuint texture, const Rect& r, float alpha, Rgba tint, UvRect uv) {
    if (texture == 0 || r.empty()) return;
    Command c{Command::Kind::Image};
    c.rect = r, c.texture = texture, c.width = alpha, c.color = tint, c.uv = uv;
    layers_.queue(std::move(c));
}

void Context::icon(std::string_view name, const Rect& r) {
    const IconSpec* spec = Icons::spec(name);
    icon(name, r, theme_.color(spec != nullptr ? spec->tone : "text.secondary"));
}

void Context::icon(std::string_view name, const Rect& r, Rgba color) {
    const std::vector<IconPath>* paths = icons_ != nullptr ? icons_->find(name) : nullptr;
    if (paths == nullptr) {  // no icon set: a visible box, never nothing
        frame(r, theme_.size("border.hairline"), color);
        return;
    }
    const float grid = icons_->grid();
    const float s = std::min(r.w, r.h) / grid;
    const float ox = r.x + (r.w - grid * s) * 0.5f, oy = r.y + (r.h - grid * s) * 0.5f;
    const float width = std::max(1.0f / scale_, icons_->stroke() * s);
    for (const IconPath& p : *paths) {
        const std::size_t n = p.points.size();
        for (std::size_t i = 0; i + 1 < n + (p.closed ? 1 : 0); ++i) {
            const auto& a = p.points[i];
            const auto& b = p.points[(i + 1) % n];
            line(ox + a[0] * s, oy + a[1] * s, ox + b[0] * s, oy + b[1] * s, width, color);
        }
        // Joints: a square of the stroke's width on each point, so corners have no notch.
        for (const auto& a : p.points) fill(Rect{ox + a[0] * s - width * 0.5f, oy + a[1] * s - width * 0.5f, width, width}, color);
    }
}

void Context::ornament_frame(const Rect& r) {
    if (!ornament_.valid()) {
        frame(r, theme_.size("border.hairline"), theme_.color("accent.gold"), theme_.size("radius.panel"));
        return;
    }
    for (const SlicePart& part : nine_slice(r, ornament_.slice, ornament_.texture_size, ornament_.slice_px)) {
        image(ornament_.texture, part.dest, 1.0f, Rgba{255, 255, 255, 255}, part.uv);
    }
}

void Context::push_clip(const Rect& r) { layers_.push_clip(r, viewport_); }
void Context::pop_clip() { layers_.pop_clip(); }

// ---------------------------------------------------------------- text metrics

namespace {
float pixels(float size, float scale) { return std::max(6.0f, std::round(size * scale)); }
}  // namespace

float Context::text_width(Face face, float size, const std::string& s, bool tabular) {
    return fonts_.measure(face, pixels(size, scale_), s, tabular) / scale_;
}
float Context::ascent(Face face, float size) { return fonts_.ascent(face, pixels(size, scale_)) / scale_; }
float Context::line_height(Face, float size, std::string_view kind) { return size * theme_.line_height(kind); }
std::vector<std::string> Context::wrap(Face face, float size, const std::string& s, float width) {
    return fonts_.wrap(face, pixels(size, scale_), s, width * scale_);
}
std::string Context::ellipsize(Face face, float size, const std::string& s, float width) {
    return fonts_.ellipsize(face, pixels(size, scale_), s, width * scale_);
}
float Context::centred_baseline(Face face, float size, float top, float height) {
    // The middle of the capitals on the middle of the box (about 0.36 of the ascent above the baseline).
    return std::round((top + height * 0.5f + ascent(face, size) * 0.36f) * scale_) / scale_;
}

// ---------------------------------------------------------------- hit areas

void Context::add_hit(Hit h) {
    h.full = h.rect;
    h.rect = intersect(h.rect, clip());
    if (!containers_.empty()) h.container = containers_.back();
    router_.add(std::move(h));
}

void Context::block(const std::string& id, const Rect& r) { add_hit(Hit{id, r, layer(), false, false, {}, {}}); }

Interaction Context::interact(const std::string& id, const Rect& r, bool enabled, bool focusable) {
    // A disabled element does not take the focus from a click, but stays in the Tab order (phase 2.8): the keyboard
    // reaches it and its tooltip says why it is off. Enter and Space do nothing on it (`activated` below).
    add_hit(Hit{id, r, layer(), false, focusable && enabled, {}, {}});
    if (focusable) focus_.add(id, modal_scopes_.empty() ? 0 : modal_scopes_.back());
    Interaction i;
    i.hovered = hover_ == id;
    i.pressed = down_ && pressed_on_ == id;
    i.clicked = enabled && released_ && click_to_ == id && click_from_ == id;  // rule 8
    i.focused = focus_.focused() == id;
    i.activated = enabled && i.focused && focus_.visible() && (key(Key::Enter) || key(Key::Space));
    return i;
}

float Context::wheel_on(const std::string& id, const Rect& r) {
    add_hit(Hit{id, r, layer(), true, false, {}, {}});
    return wheel_target_ == id ? wheel_ : 0.0f;
}

std::optional<Rect> Context::focused_in(std::string_view container) const {
    if (!focus_.visible()) return std::nullopt;
    const Hit* h = router_.find(focus_.focused());
    if (h == nullptr || h->container != container) return std::nullopt;
    return h->full;
}

void Context::tooltip(const std::string& id, const std::string& t) {
    if (!t.empty()) tips_[id] = TooltipContent{{}, t, {}, {}, {}};
}

void Context::tooltip(const std::string& id, TooltipContent content) {
    if (!content.empty()) tips_[id] = std::move(content);
}

std::string Context::shortcut_label(const std::string& shortcut) const {
    if (shortcuts_ != nullptr && shortcuts_->find(shortcut) != nullptr) return shortcuts_->keys_label(shortcut);
    return shortcut;
}

float Context::ease(float t, float seconds) const {
    if (reduced_motion_ || seconds <= 0.0f) return 1.0f;
    const float x = std::clamp(t / seconds, 0.0f, 1.0f);
    return 1.0f - (1.0f - x) * (1.0f - x) * (1.0f - x);  // cubic ease-out
}

void Context::appear(const std::string& id, const Rect& r, const char* surface_token, float seconds) {
    const auto since = shown_since_.find("appear:" + id);
    const double first = since != shown_since_.end() ? since->second : now_;
    shown_now_["appear:" + id] = first;
    const float in = ease(static_cast<float>(now_ - first), seconds);
    if (in < 1.0f) fill(r, theme_.color(surface_token, 1.0f - in));
}

bool Context::text_input_active() const {
    const std::string& f = focus_.focused();
    return !f.empty() && std::find(text_fields_shown_.begin(), text_fields_shown_.end(), f) != text_fields_shown_.end();
}

bool Context::key(Key k) const { return std::find(keys_.begin(), keys_.end(), k) != keys_.end(); }

std::optional<Rect> Context::box(std::string_view id) const {
    if (const Hit* h = router_.find(id)) return h->rect;
    return std::nullopt;
}

std::optional<Context::Shown> Context::tooltip_shown() const { return tip_shown_; }

// ---------------------------------------------------------------- modal, tooltip

void Context::begin_modal(const std::string& id, const Rect& box, const std::string& default_focus) {
    modal_layers_.push_back(layer());
    set_layer(Layer::Modal);
    // A modal over another one drawn in this frame (a confirmation over a window) covers it whole: within a layer the
    // canvas draws text after shapes, so the window's text would show through the veil without a flush in between.
    if (modals_begun_++ > 0) layers_.queue(Command{Command::Kind::Flush});
    if (!overlays_.was_open(id)) {  // it opens now: the safe answer takes the focus, the old focus is kept
        focus_.save();
        if (!default_focus.empty()) focus_.set(default_focus, true);
        cue("ui.open");  // phase 2.14
        // Phase 2.14: the Enter or Space that opened the window was used by what opened it; it must not also press the
        // window's default button in the same frame (a question opened from the keyboard closed itself on «Annulla»).
        std::erase_if(keys_, [](Key k) { return k == Key::Enter || k == Key::Space; });
    }
    overlays_.enter(id);
    block(id + ".veil", viewport_);
    // Phase 2.14: the veil comes in with the window (about 180 ms); the window's content appears under a fading cover.
    const auto since = shown_since_.find("modal:" + id);
    const double opened = since != shown_since_.end() ? since->second : now_;
    shown_now_["modal:" + id] = opened;
    const float in = ease(static_cast<float>(now_ - opened), 0.18f);
    fill(viewport_, theme_.color("surface.overlay", 0.35f + 0.65f * in));
    modal_boxes_.emplace_back(id, box);
    modal_scopes_.push_back(++modal_counter_);
    block(id, box);
    // Raised above a panel: a soft shadow, the surface, the ornament.
    fill(Rect{box.x + 2, box.y + 4, box.w, box.h}, theme_.color("surface.overlay", 0.9f), theme_.size("radius.modal"));
    fill(box, theme_.color("surface.primary"), theme_.size("radius.modal"));
    ornament_frame(box);
}

void Context::end_modal() {
    if (!modal_scopes_.empty()) modal_scopes_.pop_back();
    if (!modal_boxes_.empty()) {
        const auto [id, box] = modal_boxes_.back();
        modal_boxes_.pop_back();
        const auto it = shown_now_.find("modal:" + id);
        const float in = it != shown_now_.end() ? ease(static_cast<float>(now_ - it->second), 0.18f) : 1.0f;
        if (in < 1.0f) fill(box, theme_.color("surface.primary", 1.0f - in), theme_.size("radius.modal"));
    }
    overlays_.pop();
    if (!modal_layers_.empty()) {
        set_layer(modal_layers_.back());
        modal_layers_.pop_back();
    }
}

void Context::draw_tooltip() {
    const auto it = tips_.find(hover_);
    // Phase 2.8: the element with the keyboard focus shows its tooltip beside it at once (what it does, why it is off),
    // so the reason of a disabled action is read without the mouse; the last used of keyboard and mouse decides.
    if (focus_.visible() && (keyboard_last_ || it == tips_.end())) {
        const auto focused = tips_.find(focus_.focused());
        const Hit* h = router_.find(focus_.focused());
        if (focused != tips_.end() && h != nullptr && h->rect.w > 0 && h->rect.h > 0) {
            draw_tooltip_content(focused->second, h->rect);
            return;
        }
    }
    if (it != tips_.end() && now_ - hover_since_ >= 0.35) {
        draw_tooltip_content(it->second);
        return;
    }
    if (cursor_tip_ && hover_.empty()) draw_tooltip_content(*cursor_tip_);  // over nothing of the interface: the map's own (phase 2.4)
}

void Context::draw_tooltip_content(const TooltipContent& t, std::optional<Rect> anchor) {
    const Layer was = layer();
    set_layer(Layer::Tooltip);
    // Title 16 semibold, text 14, then the consequence, the reason (warning tone, with its icon), the keys.
    struct Line {
        Face face;
        float size;
        std::string text;
        Rgba color;
        bool warn;    // the reason: indented past its icon
        bool marked;  // the first line of the reason: the icon itself
    };
    const float pad = theme_.size("space.3"), max_w = 360.0f, md = theme_.size("font.md"), sm = theme_.size("font.sm");
    const float icon_size = theme_.size("icon.sm"), gap = theme_.size("space.2");
    std::vector<Line> lines;
    const auto add = [&](Face face, float size, const std::string& s, const char* tone, bool warn, float width) {
        bool first = true;
        for (std::string& l : wrap(face, size, s, width)) {
            lines.push_back(Line{face, size, std::move(l), theme_.color(tone), warn, warn && first});
            first = false;
        }
    };
    if (!t.title.empty()) add(Face::UiBold, md, t.title, "text.primary", false, max_w);
    if (!t.text.empty()) add(Face::Ui, sm, t.text, t.title.empty() ? "text.primary" : "text.secondary", false, max_w);
    if (!t.consequence.empty()) add(Face::Ui, sm, t.consequence, "text.gold", false, max_w);
    if (!t.reason.empty()) add(Face::Ui, sm, t.reason, "status.warning", true, max_w - icon_size - gap);
    for (const std::string& row : t.rows) add(Face::Ui, sm, row, "text.secondary", false, max_w);
    const std::string keys = t.shortcut.empty() ? std::string() : shortcut_label(t.shortcut);
    float w = 0, h = 0;
    for (const Line& l : lines) {
        w = std::max(w, text_width(l.face, l.size, l.text) + (l.warn ? icon_size + gap : 0.0f));
        h += line_height(l.face, l.size);
    }
    const float key_w = keys.empty() ? 0.0f : text_width(Face::UiBold, sm, keys) + gap * 2;
    const float key_h = keys.empty() ? 0.0f : line_height(Face::Ui, sm) + theme_.size("space.2");
    if (!keys.empty()) w = std::max(w, text_width(Face::Ui, sm, "Scorciatoia") + gap + key_w);
    if (!t.title.empty() && lines.size() > 1) h += theme_.size("space.1");
    Rect b{mx_ + 14.0f, my_ + 20.0f, w + pad * 2, h + key_h + pad * 2};
    if (anchor && anchor->w >= 240.0f && anchor->x + anchor->w + 8.0f + b.w <= viewport_.w) {  // not a button of a row: wider
        // Phase 2.14: a row of a column or of a list (wide, with neighbours under it): beside it, so that the keyboard's
        // tooltip does not cover the next entries.
        b.x = anchor->x + anchor->w + 8.0f;
        b.y = std::clamp(anchor->y, 0.0f, std::max(0.0f, viewport_.h - b.h));
    } else if (anchor) {  // under the element, or over it when there is no room below; inside the window
        b.x = std::clamp(anchor->x, 0.0f, std::max(0.0f, viewport_.w - b.w));
        b.y = anchor->y + anchor->h + 6.0f;
        if (b.y + b.h > viewport_.h) b.y = std::max(0.0f, anchor->y - b.h - 6.0f);
    } else {
        if (b.x + b.w > viewport_.w) b.x = std::max(0.0f, mx_ - b.w - 8.0f);
        if (b.y + b.h > viewport_.h) b.y = std::max(0.0f, my_ - b.h - 8.0f);
    }
    fill(Rect{b.x + 1, b.y + 2, b.w, b.h}, theme_.color("surface.overlay"), theme_.size("radius.control"));  // lifted off the page
    fill(b, theme_.color("surface.primary"), theme_.size("radius.control"));
    frame(b, theme_.size("border.hairline"), theme_.color("accent.gold"), theme_.size("radius.control"));
    float y = b.y + pad;
    std::string joined;
    for (const Line& l : lines) {
        const float lh = line_height(l.face, l.size);
        float x = b.x + pad;
        if (l.warn) {
            if (l.marked) icon("status.warning", Rect{x, y + (lh - icon_size) * 0.5f, icon_size, icon_size});
            x += icon_size + gap;
        }
        text(l.face, l.size, l.text, x, centred_baseline(l.face, l.size, y, lh), l.color);
        y += lh;
        if (&l == &lines.front() && !t.title.empty() && lines.size() > 1) y += theme_.size("space.1");
        joined += (joined.empty() ? "" : "\n") + l.text;
    }
    if (!keys.empty()) {
        y += theme_.size("space.2");
        const float lh = line_height(Face::Ui, sm);
        text(Face::Ui, sm, "Scorciatoia", b.x + pad, centred_baseline(Face::Ui, sm, y, lh), theme_.color("text.secondary"));
        const Rect cap{b.x + b.w - pad - key_w, y - 1, key_w, lh + 2};  // the key as a key cap
        fill(cap, theme_.color("surface.sunken"), theme_.size("radius.control"));
        frame(cap, theme_.size("border.hairline"), theme_.color("line.subtle"), theme_.size("radius.control"));
        text(Face::UiBold, sm, keys, cap.x + gap, centred_baseline(Face::UiBold, sm, cap.y, cap.h), theme_.color("text.primary"));
        joined += (joined.empty() ? "" : "\n") + std::string("Scorciatoia: ") + keys;
    }
    tip_shown_ = Shown{b, joined};
    set_layer(was);
}

}  // namespace aeternum::ui

#pragma once
// The interface's immediate-mode context (phase 2.2b, completed in 2.2C; PHASE_2_1_UX_ARCHITECTURE.md §5 and §8).
// Components are called every frame with the data of the view model, so nothing has to be kept in sync with the
// game's state; what must survive between frames is kept by a stable id:
// - UiStateStore: scroll positions, widths of panels, open menus, values being dragged;
// - OverlayStack: the modal windows open, from the bottom up;
// - FocusManager: the element with the keyboard focus, the Tab order, the focus kept inside a modal and given back
//   when it closes;
// - LayerStack: what each layer draws, in order, with its clips;
// - InputRouter: which element an event reaches.
//
// Input rules (tests/test_ui.cpp):
// 1. An event goes to the highest layer with an area under it — Tooltip, Modal, Overlay, Panel, Hud, then the map
//    (the event is not taken) — and within a layer to what was drawn last. The first that takes it consumes it.
// 2. A modal covers the whole window: nothing under it can be reached, by mouse or by keyboard.
// 3. A panel takes the clicks on its empty areas: they never reach the map (U14 of PHASE_2_1_GUI_UX_AUDIT.md).
// 4. Tooltips take nothing.
// 5. Tab and Shift+Tab move the focus, which is then drawn; Enter and Space activate the focused element; arrows,
//    Home, End and the page keys belong to the focused element while the focus is shown.
// 6. Esc closes the topmost thing: an open menu, then the modal (as Cancel), then the visible focus; otherwise it is
//    the game's.
// 7. The area drawn, the area clipped and the area that takes a click are the same rectangle: a hit area registered
//    inside a clip is cut by it.
// 8. A press acts on release, and only if it is released on the element where it started.
//
// Hit areas are those of the previous frame (the layout of the frame the user saw). Coordinates are logical units;
// events arrive in framebuffer pixels and are divided by the frame's scale (ui/scale.hpp).

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "ui/canvas.hpp"
#include "ui/fonts.hpp"
#include "ui/frame.hpp"
#include "ui/geometry.hpp"
#include "ui/icons.hpp"
#include "ui/shortcuts.hpp"
#include "ui/theme.hpp"

namespace aeternum::ui {

// Layers from the bottom up; the map is under all of them.
enum class Layer { Hud = 1, Panel = 2, Overlay = 3, Modal = 4, Tooltip = 5 };
inline constexpr int kLayerCount = 5;
// SelectAll, Copy, Cut, Paste: Ctrl+A, C, X, V (phase 2.14), taken only by a text field with the focus.
enum class Key { None, Tab, Enter, Space, Escape, Left, Right, Up, Down, Home, End, PageUp, PageDown, Backspace, Delete, SelectAll, Copy, Cut, Paste };
enum class MouseButton { Left, Right, Middle };

struct Event {
    enum class Type { MouseMove, MouseDown, MouseUp, Wheel, KeyDown, TextInput };
    Type type = Type::MouseMove;
    float x = 0, y = 0;  // framebuffer pixels
    MouseButton button = MouseButton::Left;
    float wheel = 0;     // notches, positive away from the user
    Key key = Key::None;
    bool shift = false;
    std::string text{};  // TextInput: what was typed, UTF-8 (phase 2.13)
};

// What an element keeps between frames.
struct WidgetState {
    float scroll = 0;
    float value = 0;
    float anchor = 0;  // the value when a drag began
    bool open = false;
    float hover = 0;  // phase 2.14: 0..1, the hover colour coming in over ~100 ms
};

class UiStateStore {
public:
    WidgetState& get(const std::string& id) { return states_[id]; }
    [[nodiscard]] bool contains(const std::string& id) const { return states_.contains(id); }
    // Forgets the elements whose id starts with `prefix` (a view that closes for good).
    void forget(std::string_view prefix);
    [[nodiscard]] std::size_t size() const { return states_.size(); }

private:
    std::unordered_map<std::string, WidgetState> states_;
};

class OverlayStack {
public:
    void begin_frame() { current_.clear(), depth_.clear(); }
    void end_frame() { previous_ = current_; }
    void push(const std::string& id) { current_.push_back(id); }
    void pop() {
        if (!depth_.empty()) depth_.pop_back();
    }
    void enter(const std::string& id) {
        push(id);
        depth_.push_back(id);
    }
    [[nodiscard]] int depth() const { return static_cast<int>(depth_.size()); }  // modals begun and not yet ended
    [[nodiscard]] bool any() const { return !previous_.empty() || !current_.empty(); }
    [[nodiscard]] const std::string* top() const { return previous_.empty() ? nullptr : &previous_.back(); }
    [[nodiscard]] bool was_open(const std::string& id) const;
    [[nodiscard]] const std::vector<std::string>& open() const { return previous_; }

private:
    std::vector<std::string> current_, previous_, depth_;
};

class FocusManager {
public:
    [[nodiscard]] const std::string& focused() const { return focused_; }
    [[nodiscard]] bool visible() const { return visible_ && !focused_.empty(); }
    void set(const std::string& id, bool visible) {
        focused_ = id;
        visible_ = visible;
    }
    void clear() { focused_.clear(), visible_ = false; }
    // Called by the elements that take the focus, in Tab order; `scope` is the modal depth they are in.
    void add(const std::string& id, int scope) { order_.push_back({id, scope}); }
    // Tab and Shift+Tab over the order of the last frame, inside the topmost scope.
    void next(bool backwards);
    // "id:scope" of the last frame's Tab order (scripts, phase 2.14).
    [[nodiscard]] std::string describe_order() const {
        std::string out;
        for (const Entry& e : previous_) out += e.id + ":" + std::to_string(e.scope) + " ";
        return out;
    }
    void begin_frame();
    void end_frame();
    // A modal opening keeps the focus it took over; closing gives it back.
    void save() { saved_.push_back(focused_); }
    void restore();
    [[nodiscard]] std::size_t order_size() const { return previous_.size(); }

private:
    struct Entry {
        std::string id;
        int scope = 0;
    };
    std::string focused_;
    bool visible_ = false;
    std::vector<Entry> order_, previous_;
    std::vector<std::string> saved_;
};

struct Hit {
    std::string id;
    Rect rect;               // clipped: where it takes the mouse
    Layer layer = Layer::Hud;
    bool scroll = false;     // takes the wheel
    bool focusable = false;  // takes the focus when pressed
    Rect full{};             // before the clip: where it is (a scroll area brings a focused row into view)
    std::string container;   // the scroll area it was drawn in, if any
};

class InputRouter {
public:
    // The element on top at a point (rule 1), among the areas of the last frame; nullptr if none.
    [[nodiscard]] const Hit* at(float x, float y) const;
    // The scroll area on top at a point, unless something higher covers it there.
    [[nodiscard]] const Hit* scroll_at(float x, float y) const;
    [[nodiscard]] const Hit* find(std::string_view id) const;
    void begin_frame() { current_.clear(); }
    void add(Hit h) { current_.push_back(std::move(h)); }
    void end_frame() { previous_.swap(current_); }
    [[nodiscard]] const std::vector<Hit>& areas() const { return previous_; }

private:
    std::vector<Hit> current_, previous_;
};

// What each layer draws this frame, with its clips; replayed bottom-up with a flush between layers, so a layer covers
// everything below it (shapes, images and text alike).
class LayerStack {
public:
    struct Command {
        enum class Kind { Rect, Frame, Line, Triangle, Text, Image, PushClip, PopClip, Flush } kind;
        explicit Command(Kind k) : kind(k) {}
        Rect rect{};
        Rgba color{};
        float radius = 0, width = 0, size = 0;
        float pts[6] = {};
        Face face = Face::Ui;
        std::string text;
        bool tabular = false;
        gl::GLuint texture = 0;
        UvRect uv{};
    };
    void clear();
    void set(Layer l) { current_ = l; }
    [[nodiscard]] Layer current() const { return current_; }
    void queue(Command c) { commands_[index()].push_back(std::move(c)); }
    // Clips of the current layer; each already intersected with the one below.
    void push_clip(const Rect& r, const Rect& viewport);
    void pop_clip();
    [[nodiscard]] Rect clip(const Rect& viewport) const;
    void replay(Canvas& canvas) const;
    // Draws what one layer has queued so far, now, and forgets it (phase 2.5: the HUD's chrome under the native
    // panels drawn after it in the same frame).
    void replay_now(Canvas& canvas, Layer l);
    [[nodiscard]] std::size_t size(Layer l) const { return commands_[static_cast<int>(l) - 1].size(); }

private:
    void replay_one(Canvas& canvas, int l) const;
    [[nodiscard]] int index() const { return static_cast<int>(current_) - 1; }
    Layer current_ = Layer::Hud;
    std::vector<Command> commands_[kLayerCount];
    std::vector<Rect> clips_[kLayerCount];
};

// What happened to an element this frame.
struct Interaction {
    bool hovered = false, pressed = false, clicked = false, activated = false, focused = false;
    [[nodiscard]] bool triggered() const { return clicked || activated; }
};

// A tooltip that says something: what the element is, what it does, what follows, why it is disabled, its key.
struct TooltipContent {
    std::string title;
    std::string text;
    std::string consequence;  // what happens (an action) or what the value is made of
    std::string reason;       // why it cannot be done now
    std::string shortcut;     // a command id (its keys are looked up) or a key label
    std::vector<std::string> rows{};  // further lines, each its own (the map's tooltips, phase 2.4)
    [[nodiscard]] bool empty() const {
        return title.empty() && text.empty() && consequence.empty() && reason.empty() && shortcut.empty() && rows.empty();
    }
};

class Context {
public:
    Context(const Theme& theme, Fonts& fonts, const Icons* icons = nullptr) : theme_(theme), fonts_(fonts), icons_(icons) {}

    // An event between two frames; true when the interface takes it (the map and the game must not see it).
    bool handle(const Event& e);
    void begin_frame(float width_px, float height_px, float scale, double now);
    void end_frame(Canvas& canvas);
    // Draws now what layer `l` has queued so far (its hit areas stay): what is drawn natively afterwards covers it.
    void draw_layer_now(Canvas& canvas, Layer l) { layers_.replay_now(canvas, l); }

    [[nodiscard]] Rect viewport() const { return viewport_; }
    [[nodiscard]] float scale() const { return scale_; }
    [[nodiscard]] double now() const { return now_; }
    // Phase 2.14, «Riduci animazioni»: no movement that is not needed (slides, blinking, drifting); changes of state still
    // show at once (colours, frames, the focus ring). Set by the application from the player's preference.
    void set_reduced_motion(bool v) { reduced_motion_ = v; }
    [[nodiscard]] bool reduced_motion() const { return reduced_motion_; }
    // Seconds since the last frame (0..0.1): the animations of the components follow real time, not frames.
    [[nodiscard]] float dt() const { return dt_; }
    // An animation from 0 to 1 over `seconds`, eased out (fast, then slowing): 1 at once with reduced motion.
    [[nodiscard]] float ease(float t, float seconds) const;
    // Sounds of the components (phase 2.14): "ui.press", "ui.open", "ui.select", "ui.confirm"; the application plays them.
    std::function<void(std::string_view)> on_cue;
    void cue(std::string_view id) {
        if (on_cue) on_cue(id);
    }
    // A surface that appears (a page, a panel): drawn over `r` at the end of its content, in the colour of the surface
    // under it, fading out over `seconds` from the first frame `id` was shown. Nothing with reduced motion.
    void appear(const std::string& id, const Rect& r, const char* surface_token, float seconds = 0.18f);
    [[nodiscard]] const Theme& theme() const { return theme_; }
    [[nodiscard]] Fonts& fonts() { return fonts_; }
    [[nodiscard]] const Icons* icons() const { return icons_; }
    UiStateStore& states() { return states_; }
    WidgetState& state(const std::string& id) { return states_.get(id); }
    FocusManager& focus() { return focus_; }
    OverlayStack& overlays() { return overlays_; }
    [[nodiscard]] const InputRouter& router() const { return router_; }
    // The keyboard commands, for the keys shown in tooltips (optional).
    void set_shortcuts(const Shortcuts* s) { shortcuts_ = s; }
    [[nodiscard]] const Shortcuts* shortcuts() const { return shortcuts_; }
    // The frame ornament of panels and modals (optional; without it a plain rule is drawn).
    void set_ornament(const Ornament& o) { ornament_ = o; }
    [[nodiscard]] const Ornament& ornament() const { return ornament_; }

    // Drawing, queued in the current layer, inside the current clip.
    void set_layer(Layer l) { layers_.set(l); }
    [[nodiscard]] Layer layer() const { return layers_.current(); }
    void fill(const Rect& r, Rgba color, float radius = 0);
    void frame(const Rect& r, float width, Rgba color, float radius = 0);
    void line(float x0, float y0, float x1, float y1, float width, Rgba color);
    void triangle(float x0, float y0, float x1, float y1, float x2, float y2, Rgba color);
    void text(Face face, float size, const std::string& s, float x, float baseline, Rgba color, bool tabular = false);
    void image(gl::GLuint texture, const Rect& r, float alpha = 1.0f, Rgba tint = Rgba{255, 255, 255, 255}, UvRect uv = {});
    // An icon by semantic name ("action.close") or resource name ("x"); its tone and size come from the registry
    // when the caller gives none.
    void icon(std::string_view name, const Rect& r, Rgba color);
    void icon(std::string_view name, const Rect& r);
    // The ornamental nine-slice frame around `r` (or a rule, without an ornament).
    void ornament_frame(const Rect& r);
    void push_clip(const Rect& r);
    void pop_clip();
    [[nodiscard]] Rect clip() const { return layers_.clip(viewport_); }

    // Text metrics in logical units, at the pixel size the text is baked at.
    [[nodiscard]] float text_width(Face face, float size, const std::string& s, bool tabular = false);
    [[nodiscard]] float ascent(Face face, float size);
    // kind: "body" (1.35) or "title" (1.15), from the tokens.
    [[nodiscard]] float line_height(Face face, float size, std::string_view kind = "body");
    [[nodiscard]] std::vector<std::string> wrap(Face face, float size, const std::string& s, float width);
    [[nodiscard]] std::string ellipsize(Face face, float size, const std::string& s, float width);
    // The baseline that centres one line of `size` in a box from `top`, `height` high.
    [[nodiscard]] float centred_baseline(Face face, float size, float top, float height);

    // A surface that takes the mouse (a panel, a bar): clicks, wheel and hover stop here (rule 3).
    void block(const std::string& id, const Rect& r);
    // An element that reacts: hover, press, click, keyboard focus and activation.
    Interaction interact(const std::string& id, const Rect& r, bool enabled = true, bool focusable = true);
    // A scroll area: the wheel over it (and not over something higher) is returned for it.
    float wheel_on(const std::string& id, const Rect& r);
    // Scroll areas being drawn: hit areas registered inside remember theirs (Hit::container).
    void begin_container(const std::string& id) { containers_.push_back(id); }
    void end_container() {
        if (!containers_.empty()) containers_.pop_back();
    }
    // The unclipped box, in the last frame, of the focused element if it was drawn inside `container`.
    [[nodiscard]] std::optional<Rect> focused_in(std::string_view container) const;
    void tooltip(const std::string& id, const std::string& text);
    void tooltip(const std::string& id, TooltipContent content);
    // A tooltip that follows the cursor where no element of the interface is (the map's province, army, ruler: phase
    // 2.4). Shown at once, in the tooltip layer and style; an element's own tooltip, or any element under the cursor,
    // wins. Called every frame it should show.
    void cursor_tooltip(TooltipContent content) { cursor_tip_ = std::move(content); }
    // "Spazio": the keys of a command id, or the text itself when it is not a command.
    [[nodiscard]] std::string shortcut_label(const std::string& shortcut) const;

    // Modal windows: the veil, the focus kept inside, Esc (rule 2 and 6).
    void begin_modal(const std::string& id, const Rect& box, const std::string& default_focus);
    void end_modal();
    [[nodiscard]] bool escape_for(const std::string& id) const { return escape_ && overlays_.top() != nullptr && *overlays_.top() == id; }
    [[nodiscard]] bool modal_open() const { return overlays_.any(); }

    // One menu (a dropdown) open at a time; a click elsewhere or Esc closes it.
    [[nodiscard]] bool menu_open(const std::string& id) const { return open_menu_ == id; }
    void open_menu(const std::string& id) { open_menu_ = id; }
    void close_menu() { open_menu_.clear(); }

    // Text fields (phase 2.13): a field registers itself while drawn; while one has the focus, typed text goes to it and
    // the keys it uses (letters, Space, Backspace, Enter) are not the game's shortcuts. The application starts the
    // system's text input while this is true (an input method, the on-screen keyboard).
    void text_field_here(const std::string& id) { text_fields_.push_back(id); }
    [[nodiscard]] bool text_input_active() const;
    [[nodiscard]] const std::string& typed() const { return typed_; }
    // The system's clipboard (phase 2.14), given by the application; without them Copy and Paste do nothing.
    std::function<std::string()> get_clipboard;
    std::function<void(const std::string&)> set_clipboard;

    // Input of this frame.
    [[nodiscard]] bool key(Key k) const;
    [[nodiscard]] bool key_shift() const { return shift_; }
    [[nodiscard]] float mouse_x() const { return mx_; }
    [[nodiscard]] float mouse_y() const { return my_; }
    [[nodiscard]] float press_x() const { return press_x_; }  // where the current press began
    [[nodiscard]] float press_y() const { return press_y_; }
    [[nodiscard]] bool mouse_down() const { return down_; }
    // `id` is held down: the element being dragged (a scroll thumb, the edge of a panel).
    [[nodiscard]] bool dragging(const std::string& id) const { return down_ && pressed_on_ == id; }
    // `id` was pressed this frame (the start of a drag: keep the value it starts from).
    [[nodiscard]] bool pressed_now(const std::string& id) const { return pressed_new_ && pressed_on_ == id; }
    [[nodiscard]] const std::string& hovered() const { return hover_; }
    [[nodiscard]] const std::string& pressed_on() const { return pressed_on_; }
    [[nodiscard]] bool released_this_frame() const { return released_; }
    [[nodiscard]] const std::string& released_on() const { return click_to_; }

    // What the tests and scripts read.
    [[nodiscard]] std::optional<Rect> box(std::string_view id) const;
    [[nodiscard]] bool wants_mouse(float x_px, float y_px) const { return router_.at(x_px / scale_, y_px / scale_) != nullptr; }
    struct Shown {
        Rect rect;
        std::string text;  // all the lines, joined
    };
    [[nodiscard]] std::optional<Shown> tooltip_shown() const;

private:
    using Command = LayerStack::Command;
    bool take_key(const Event& e);
    void draw_tooltip();
    void draw_tooltip_content(const TooltipContent& t, std::optional<Rect> anchor = std::nullopt);
    std::optional<TooltipContent> cursor_tip_;
    void add_hit(Hit h);

    const Theme& theme_;
    Fonts& fonts_;
    const Icons* icons_;
    const Shortcuts* shortcuts_ = nullptr;
    Ornament ornament_{};
    UiStateStore states_;
    OverlayStack overlays_;
    FocusManager focus_;
    InputRouter router_;
    LayerStack layers_;

    Rect viewport_{};
    float scale_ = 1.0f;
    double now_ = 0;
    bool reduced_motion_ = false;
    float dt_ = 0;
    std::unordered_map<std::string, double> shown_since_, shown_now_;  // appear(): first frame of each surface shown
    std::vector<std::pair<std::string, Rect>> modal_boxes_;
    // Phase 2.14: the Tab order is kept inside the window on top, the one begun last in the frame (two windows of the same
    // depth, a question over a page, are told apart): each begin_modal gets the next number, its elements that scope.
    int modal_counter_ = 0;
    std::vector<int> modal_scopes_;
    std::unordered_map<std::string, TooltipContent> tips_;
    std::optional<Shown> tip_shown_;
    std::vector<std::string> containers_;

    // Input gathered by handle() since the last frame.
    float mx_ = -1e9f, my_ = -1e9f, press_x_ = 0, press_y_ = 0;
    bool down_ = false, released_ = false, shift_ = false, escape_ = false, pressed_new_ = false;
    // pressed_on_: where the button went down (kept while it is held: drags); click_from_/click_to_: the press and
    // release of the click completed since the last frame (a new press may already have begun).
    std::string pressed_on_, click_from_, click_to_, hover_, open_menu_, wheel_target_;
    float wheel_ = 0;
    double hover_since_ = 0;
    bool keyboard_last_ = false;  // Tab moved the focus after the last mouse move
    std::vector<Key> keys_;
    std::string typed_;                                     // text typed since the last frame
    std::vector<std::string> text_fields_, text_fields_shown_;  // drawn in this frame / the last one
    std::vector<Layer> modal_layers_;  // the layer to go back to at end_modal
    int modals_begun_ = 0;             // in this frame: the second one flushes the first (begin_modal)
};

}  // namespace aeternum::ui

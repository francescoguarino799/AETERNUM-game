#pragma once
// The interface's components (phase 2.2b, completed in 2.2C; PHASE_2_2_DESIGN_SYSTEM.md §6). Each is a function called
// every frame with the data to show; it draws through the Context and returns what the user did this frame.
//
// One visual language for all of them, from the tokens only:
// - controls: compact 30, standard 38, prominent 46 units high; radius.control; text 16 (14 on compact controls);
// - text: body 16, secondary 14, compact labels 12 only where needed, section titles 20, panel titles 24, main 32,
//   display 48; IM FELL only for titles and names of states; line height 1.35 for text, 1.15 for titles;
// - states: normal, hover, pressed, focused (a gold ring), disabled (muted, with the reason in the tooltip);
// - tooltips say something the label does not: description, consequence, reason, keys.

#include <functional>
#include <string>
#include <vector>

#include "ui/context.hpp"
#include "ui/layout.hpp"

namespace aeternum::ui {

enum class ButtonStyle { Primary, Secondary, Danger, Quiet };

struct ButtonOptions {
    ButtonStyle style = ButtonStyle::Secondary;
    bool enabled = true;
    std::string reason;       // why it is disabled
    std::string description;  // what it does
    std::string consequence;  // what follows (an irreversible action, a cost)
    std::string command;      // the keyboard command that does the same (its keys go in the tooltip)
    std::string icon;         // a semantic icon name, before the label or alone
    bool selected = false;
    const char* cue = "ui.press";  // phase 2.14: the sound when activated (nullptr: none, the caller plays its own)
    [[nodiscard]] static ButtonOptions of(ButtonStyle s) {
        ButtonOptions o;
        o.style = s;
        return o;
    }
};

// True when pressed and released on it (rule 8), or activated from the keyboard.
bool button(Context& ctx, const std::string& id, const std::string& label, const Rect& r, const ButtonOptions& options = {});
// A square button with an icon only: its tooltip names it (from the icon registry unless `options.description` does).
bool icon_button(Context& ctx, const std::string& id, const std::string& icon, const Rect& r, ButtonOptions options = {});

struct TextStyle {  // align: horizontal (Stretch is Start)
    Face face = Face::Ui;
    float size = 16;  // logical em size (font.md)
    Rgba color{242, 239, 230, 255};
    Align align = Align::Start;
    bool tabular = false;  // figures of equal width: numbers and dates in columns
};
// The theme's text style: a size token ("font.sm") and a colour token ("text.secondary").
[[nodiscard]] TextStyle text_style(const Context& ctx, Face face, const char* size_token, const char* color_token, Align align = Align::Start,
                                   bool tabular = false);

// One line in `r`, cut with "…" if it does not fit; a cut line shows the whole text on hover when `id` is given.
void label(Context& ctx, const Rect& r, const std::string& text, const TextStyle& style, const std::string& id = {});
// Lines wrapped to the width of `r`, from its top; returns the height used. Titles (IM FELL) use the title line height.
float paragraph(Context& ctx, const Rect& r, const std::string& text, const TextStyle& style);
// Phase 2.8: lines wrapped to `width` with nothing lost: at spaces, then a word wider than the line (an id, a path) is
// broken after one of / _ - . : | , ; and only where there is none between letters. A newline starts a new line.
[[nodiscard]] std::vector<std::string> wrap_lines(Context& ctx, Face face, float size, const std::string& text, float width);
// The height `paragraph` would use.
[[nodiscard]] float paragraph_height(Context& ctx, float width, const std::string& text, const TextStyle& style);

// A surface that takes every click on it (none reaches the map), with an optional title. Returns the inner area.
Rect panel(Context& ctx, const std::string& id, const Rect& r, const std::string& title = {});
// The decorative frame: the ornament (or the rule of the documents on parchment).
void frame_box(Context& ctx, const Rect& r, bool document = false);

// A side panel: header (emblem, title, subtitle, collapse, close), body, optional footer; resizable by dragging its
// inner edge (or with the arrows when that edge has the focus), between a minimum and a maximum width; collapsible to
// a strip. Its width and state are kept by id.
enum class Edge { Left, Right };
struct SidePanelSpec {
    std::string title, subtitle;
    gl::GLuint emblem = 0;
    float emblem_aspect = 1.5f;
    Rgba emblem_plate{0, 0, 0, 0};  // phase 2.12.2: a light plate under an emblem drawn in dark lines (alpha 0: none)
    Edge edge = Edge::Right;
    float default_width = 440, min_width = 380, max_width = 560;
    bool closable = true, collapsible = true, resizable = true;
    float footer_height = 0;    // 0: no footer
    std::string close_command;  // the keyboard command that closes it (its keys go in the tooltip)
    float offset = 0;           // pushes the panel out past its edge (sliding in and out)
};
struct SidePanel {
    Rect frame, header, body, footer;
    float width = 0;
    bool closed = false;     // the close button, this frame
    bool collapsed = false;
};
SidePanel side_panel(Context& ctx, const std::string& id, const Rect& column, const SidePanelSpec& spec);

struct Tab {
    std::string label;
    bool enabled = true;
    std::string reason;  // why it is disabled
};
struct TabBarResult {
    int clicked = -1;      // the tab chosen this frame, or -1
    int inline_count = 0;  // tabs shown in the bar
    int overflow = 0;      // tabs in the "More" menu
};
// Tabs that fit are shown in order; the others go to a "More" menu: no tab ever disappears. The active tab is
// underlined (in "More" too). Left and Right move between tabs when one has the focus.
TabBarResult tab_bar(Context& ctx, const std::string& id, const std::vector<Tab>& tabs, int active, const Rect& r, const std::string& more_label);
TabBarResult tab_bar(Context& ctx, const std::string& id, const std::vector<std::string>& labels, int active, const Rect& r,
                     const std::string& more_label);

// A scroll area: content taller than the view scrolls with the wheel, the scroll bar (drag the thumb, click the
// track) and the keyboard (the thumb takes the focus: arrows, page keys, Home, End); what is drawn between begin and
// end is clipped to the view (cut at the edge, and not clickable outside it); an element that gets the keyboard focus
// inside is brought into view.
struct Scroll {
    std::string id;
    Rect view;     // the visible area, less the scroll bar
    float offset;  // how far the content is scrolled
    float content;
};
// The width of the view of a scroll area of width `w` when its content does not fit (the bar takes the rest):
// measure the content at this width, or rows that wrap differently make it taller than measured.
[[nodiscard]] inline float scroll_view_width(float w) { return w > 16.0f ? w - 16.0f : 0.0f; }
// `step`: how far one notch of the wheel or one arrow key scrolls.
Scroll begin_scroll(Context& ctx, const std::string& id, const Rect& r, float content_height, float step = 48.0f);
void end_scroll(Context& ctx, const Scroll& s);

// A long list: only the rows in view are drawn (partial rows at the edges, clipped), whatever the count.
void list(Context& ctx, const std::string& id, const Rect& r, int count, float row_height, const std::function<void(int index, const Rect& row)>& draw_row);

enum class ConfirmResult { None, Confirm, Cancel, Extra };
// A confirmation: a veil over everything, title, consequences, Cancel (the default focus) and the action. Esc and
// Cancel cancel; a click on the veil does nothing and does not move the focus. Its width follows the text, between a
// minimum and a maximum; a body longer than the window scrolls.
ConfirmResult confirm(Context& ctx, const std::string& id, const std::string& title, const std::string& body, const std::string& confirm_label,
                      const std::string& cancel_label, bool danger = true, const std::string& extra_label = {});  // phase 4.4: a third, neutral answer (Extra)

// A value between min and max: drag, click on the track, or Left/Right/Home/End with the focus. True when changed.
bool slider(Context& ctx, const std::string& id, const Rect& r, float& value, float min, float max, float step);
// A whole number with − and + buttons, Up/Down with the focus. True when changed.
bool number_input(Context& ctx, const std::string& id, const Rect& r, int& value, int min, int max, int step = 1);
// On or off (phase 2.3): a switch with its state written beside it ("Attivo", "Disattivo"), never colour alone. A click,
// or Enter and Space with the focus, changes it. `r` is the whole control, switch and word. True when changed.
bool toggle(Context& ctx, const std::string& id, const Rect& r, bool& value, bool enabled = true, const std::string& reason = {});
// One of a few values (phase 2.3): the value between a previous and a next arrow, Left and Right with the focus. It
// stops at the ends (the arrow there is off). True when changed.
bool choice(Context& ctx, const std::string& id, const Rect& r, const std::vector<std::string>& values, int& index, bool enabled = true,
            const std::string& reason = {});

// The minimal chart adapter: a series as a line over its range, with the zero line when the range crosses it.
struct ChartSeries {
    std::vector<float> values;
    Rgba color;
};
void line_chart(Context& ctx, const Rect& r, const std::vector<ChartSeries>& series);
void bar_chart(Context& ctx, const Rect& r, const std::vector<float>& values, Rgba positive, Rgba negative);

// A line of text (phase 2.13): click or Tab to it, then type; Backspace deletes the last character, Enter submits.
// The caret stays at the end (no selection, no moving inside the text). `max_chars` counts characters, not bytes.
struct TextFieldOptions {
    std::string placeholder;  // shown while empty and without the focus
    std::size_t max_chars = 60;
    bool enabled = true;
    std::string reason;  // why it is disabled
    bool invalid = false;  // the frame in the colour of danger (the reason is said next to it by the caller)
};
struct TextFieldResult {
    bool changed = false;
    bool submitted = false;  // Enter with the focus on it
};
TextFieldResult text_field(Context& ctx, const std::string& id, const Rect& r, std::string& value, const TextFieldOptions& options = {});

// The focus ring around an element, when the keyboard focus is shown on it.
void focus_ring(Context& ctx, const std::string& id, const Rect& r);

}  // namespace aeternum::ui

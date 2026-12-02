#pragma once
// Phase 2.2, native prototype: the component layer proposed for phase 2.2b (PHASE_2_1_UX_ARCHITECTURE.md §8), small and
// complete enough to be measured against RmlUi. Immediate mode (called every frame, nothing to keep in sync with the
// model) with the state that must survive between frames kept by id (hover, press, focus, scroll, open menus, tooltip).
// Layers decide both who takes a click and what is drawn on top (PHASE_2_1_UX_ARCHITECTURE.md §5): an event goes to the
// highest layer that has a box under it; a modal covers the whole window, so nothing under it can be reached.

#include <SDL3/SDL.h>

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "native/text.hpp"
#include "native/theme.hpp"

namespace ui22::native {

struct Box {
    float x = 0, y = 0, w = 0, h = 0;
    [[nodiscard]] bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

enum class Layer { Hud = 1, Panel = 2, Overlay = 3, Modal = 4, Tooltip = 5 };
enum class Style { Primary, Secondary, Danger, Quiet };

class Ui {
public:
    Ui(render::MapRenderer& renderer, Theme& theme, Fonts& fonts) : r_(renderer), theme_(theme), fonts_(fonts) {}

    // Events between frames: true when the UI takes the event (the map must not see it).
    bool handle(const SDL_Event& e, float pixel_scale);
    void begin(int width, int height, double now);
    void end();

    void layer(Layer l) { layer_ = l; }
    // Drawing, queued in the current layer.
    void rect(Box b, render::Rgba c);
    void border(Box b, float width, render::Rgba c);
    void text(Face f, float size, const std::string& s, float x, float baseline, render::Rgba c);
    void image(gl::GLuint texture, Box b);
    void triangle(float x0, float y0, float x1, float y1, float x2, float y2, render::Rgba c);
    // A surface that takes the mouse (a panel): clicks, wheel and hover stop here.
    void block(const std::string& id, Box b);

    // Components. Each returns what happened this frame.
    bool button(const std::string& id, const std::string& label, Box b, Style style, bool enabled = true, const std::string& reason = {});
    int tab_bar(const std::string& id, const std::vector<std::string>& labels, int active, Box b, const std::string& more_label);  // tab clicked or -1
    void scroll_list(const std::string& id, Box b, int count, float row_height, float& scroll, const std::function<void(int index, Box row)>& draw_row);
    void tooltip(const std::string& id, const std::string& text);  // shown after a short hover on the element id
    void focusable(const std::string& id);                          // in the order of Tab, this frame
    [[nodiscard]] bool key(SDL_Keycode k) const;                    // pressed this frame
    void set_focus(const std::string& id) { focus_ = id; }
    [[nodiscard]] const std::string& focus() const { return focus_; }
    [[nodiscard]] float text_width(Face f, float size, const std::string& s) { return fonts_.measure(f, size, s); }

    // What the tests read.
    [[nodiscard]] std::optional<Box> box(const std::string& id) const;
    [[nodiscard]] bool tooltip_shown(Box& b, std::string& text) const;
    int tabs_inline = 0, tabs_overflow = 0;

    Theme& theme() { return theme_; }
    Fonts& fonts() { return fonts_; }

private:
    struct Hit { std::string id; Box box; Layer layer; bool scroll = false; };
    struct Cmd {
        enum Kind { Rect, Text, Image, Tri } kind;
        Box b;
        render::Rgba c;
        Face face = Face::Ui;
        float size = 0;
        std::string s;
        gl::GLuint tex = 0;
        float tri[6] = {};
    };
    [[nodiscard]] const Hit* hit_at(float x, float y, bool scroll_only = false) const;
    void hit(const std::string& id, Box b, bool scroll = false);

    render::MapRenderer& r_;
    Theme& theme_;
    Fonts& fonts_;
    Layer layer_ = Layer::Hud;
    std::map<Layer, std::vector<Cmd>> cmds_;
    std::vector<Hit> hits_, prev_;
    int width_ = 0, height_ = 0;
    double now_ = 0;
    // Input of the frame, gathered by handle().
    float mx_ = -1, my_ = -1;
    std::string pressed_on_, released_on_, wheel_on_;
    bool released_ = false;
    float wheel_ = 0;
    std::vector<SDL_Keycode> keys_;
    // State kept by id.
    std::string hover_, focus_, open_menu_;
    double hover_since_ = 0;
    std::map<std::string, std::string> tips_;
    Box tip_box_{};
    std::string tip_text_;
    std::vector<std::string> focus_order_, prev_focus_order_;
};

}  // namespace ui22::native

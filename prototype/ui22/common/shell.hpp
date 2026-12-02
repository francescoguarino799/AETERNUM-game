#pragma once
// Phase 2.2 prototypes: what the native and the RmlUi prototypes share. A window with the game's map underneath (the real
// world.aegeo drawn by render::MapRenderer), the model, the strings, and three harnesses run identically on both:
// a scripted input test made of real SDL events, a measure of the UI's frame time and memory, and screenshots.

#include <SDL3/SDL.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "common/i18n.hpp"
#include "common/ns.hpp"
#include "common/model.hpp"
#include "map/camera.hpp"
#include "render/map_renderer.hpp"

namespace ui22 {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    [[nodiscard]] bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    [[nodiscard]] bool within(float W, float H) const { return x >= 0 && y >= 0 && x + w <= W + 0.5f && y + h <= H + 0.5f; }
    [[nodiscard]] float cx() const { return x + w * 0.5f; }
    [[nodiscard]] float cy() const { return y + h * 0.5f; }
};

struct Options {
    std::filesystem::path root;
    int width = 1600, height = 900;  // window size in logical units (SDL window coordinates)
    bool hidden = false;
    float display_scale = 0;  // 0: ask SDL; otherwise simulated (the window is then width*ds x height*ds)
    float user_scale = 1.0f;
    std::string lang = "it";
    std::string font = "ss3";  // ss3 (Source Sans 3) or plex (IBM Plex Sans): the A/B of the type
    std::string shot;          // BMP written after the first frames, then exit
    bool test = false;         // run the input script and exit
    int measure_frames = 0;    // measure the UI over N frames, vsync off, and exit
    bool modal = false;        // open the modal before the shot
    bool no_ui = false;        // measure the map alone: the reference for the UI's cost
};

class Shell;

// One UI implementation. Rects are in drawable pixels, origin top left.
class Backend {
public:
    virtual ~Backend() = default;
    [[nodiscard]] virtual std::string name() const = 0;
    [[nodiscard]] virtual std::string init(Shell& shell) = 0;
    virtual bool handle(const SDL_Event& event) = 0;  // true: the UI took the event, the map must not see it
    virtual void frame() = 0;                          // layout and draw over the map, every frame
    virtual void resize() = 0;                         // size or scale changed
    virtual void strings_changed() = 0;                // language changed
    [[nodiscard]] virtual std::optional<Rect> rect_of(const std::string& id) = 0;
    [[nodiscard]] virtual std::string text_of(const std::string& id) = 0;
    [[nodiscard]] virtual bool tooltip(Rect& box, std::string& text) = 0;  // the tooltip shown now
    [[nodiscard]] virtual int tabs_inline() = 0;        // tabs shown in the bar
    [[nodiscard]] virtual int tabs_in_overflow() = 0;   // tabs reachable through "more"
    [[nodiscard]] virtual bool modal_text_fits() = 0;   // the modal body is wrapped inside its box
    virtual void shutdown() = 0;
};

class Shell {
public:
    explicit Shell(Options options) : options_(std::move(options)) {}
    int run(Backend& backend);  // process exit code

    Options& options() { return options_; }
    Model& model() { return model_; }
    Strings& strings() { return strings_; }
    render::MapRenderer& renderer() { return *renderer_; }
    SDL_Window* window() { return window_; }
    [[nodiscard]] int width() const { return width_; }    // drawable pixels
    [[nodiscard]] int height() const { return height_; }
    [[nodiscard]] float pixel_scale() const { return pixel_scale_; }  // drawable pixels per window unit
    // The one scale of the interface: display content scale x user scale (tokens are in logical units at 100%).
    [[nodiscard]] float scale() const { return display_scale_ * options_.user_scale; }
    [[nodiscard]] std::filesystem::path font_ui() const;
    [[nodiscard]] std::filesystem::path font_ui_bold() const;
    [[nodiscard]] std::filesystem::path font_historic() const { return options_.root / "assets/fonts/IMFeENrm28P.ttf"; }
    [[nodiscard]] double seconds() const;
    void reload_strings();

private:
    bool open_window(std::string& error);
    bool load_map(std::string& error);
    void handle_map(const SDL_Event& e);
    void draw_map();
    bool pump(Backend& backend);  // events; false on quit
    void render_frame(Backend& backend, bool ui);
    bool write_bmp(const std::string& file);
    int run_test(Backend& backend);
    int run_measure(Backend& backend);
    void push_mouse(float x, float y, int button, bool down);
    void push_move(float x, float y);
    void push_wheel(float x, float y, float dy);
    void push_key(SDL_Keycode key);
    void frames(Backend& backend, int n);

    Options options_;
    Model model_;
    Strings strings_;
    SDL_Window* window_ = nullptr;
    SDL_GLContext context_ = nullptr;
    std::unique_ptr<render::MapRenderer> renderer_;
    std::unique_ptr<map::Camera> camera_;
    int width_ = 0, height_ = 0;
    float pixel_scale_ = 1, display_scale_ = 1;
};

[[nodiscard]] std::size_t private_bytes();
[[nodiscard]] Options parse_options(int argc, char** argv);

}  // namespace ui22

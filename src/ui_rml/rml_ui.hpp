#pragma once
// RmlUi prototype (docs/rmlui-evaluation.md): the RmlUi library behind one
// class. It owns the RmlUi context, the fonts, the document and its "hud" data
// model; the caller gives it a render interface (OpenGL 3 in the game, a
// counting fake in the tests) and a system interface (SDL in the game). It
// knows nothing of SDL or OpenGL: the game turns its events into the calls
// below (app/rml_prototype.cpp).
//
// RmlUi is a process-wide library (Rml::Initialise): one manager at a time.

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ui_rml/hud_view.hpp"

namespace Rml {
class Context;
class ElementDocument;
class RenderInterface;
class SystemInterface;
}  // namespace Rml

namespace aeternum::ui_rml {

struct RmlUiConfig {
    std::filesystem::path document;            // .rml (its .rcss is linked from it)
    std::vector<std::filesystem::path> fonts;  // .ttf faces; the first is the default
    int width = 1600, height = 900;            // drawable pixels
    float dp_ratio = 1.0f;                     // drawable pixels per dp
};

class RmlUiManager {
public:
    RmlUiManager();
    ~RmlUiManager();  // shuts down if still running
    RmlUiManager(const RmlUiManager&) = delete;
    RmlUiManager& operator=(const RmlUiManager&) = delete;

    // The interfaces must outlive shutdown(). Empty string = ready.
    [[nodiscard]] std::string init(Rml::RenderInterface& render, Rml::SystemInterface& system, const RmlUiConfig& config);
    void shutdown();
    [[nodiscard]] bool running() const { return context_ != nullptr; }

    // Re-reads the document and its style sheet from disk (development).
    [[nodiscard]] std::string reload();

    // What the buttons ask: "pause", "speed:N", "close". The game runs them through
    // its own interfaces (clock, selection); the UI never changes the state itself.
    void set_action_handler(std::function<void(const std::string&)> handler) { on_action_ = std::move(handler); }

    // New values: the variables of the data model that changed are marked dirty.
    // Returns true when something changed.
    bool set_view(const HudView& view);
    [[nodiscard]] const HudView& view() const { return view_; }
    void set_panel_open(bool open);
    [[nodiscard]] bool panel_open() const { return panel_open_; }

    void resize(int width, int height, float dp_ratio);

    // Input in drawable pixels. Each returns true when the UI used the event:
    // the map must then ignore it.
    bool mouse_move(int x, int y, int modifiers);
    bool mouse_down(int button, int modifiers);
    bool mouse_up(int button, int modifiers);
    bool mouse_wheel(float delta_y, int modifiers);
    // True while the cursor is over a panel of the UI (not over the map).
    [[nodiscard]] bool over_ui() const;

    void update();  // layout and data bindings; once per frame before render()
    void render();  // between the renderer's BeginFrame and EndFrame

    [[nodiscard]] Rml::Context* context() const { return context_; }
    [[nodiscard]] Rml::ElementDocument* document() const { return document_; }
    [[nodiscard]] const std::string& tab() const { return tab_; }
    [[nodiscard]] const std::string& tooltip_text() const { return tip_text_; }

private:
    bool bind_model();
    void show_tip(const std::string& key, float x, float y);

    Rml::Context* context_ = nullptr;
    Rml::ElementDocument* document_ = nullptr;
    RmlUiConfig config_;
    std::function<void(const std::string&)> on_action_;
    HudView view_;
    bool panel_open_ = true;
    std::string tab_ = "economy";
    std::string tip_key_, tip_title_, tip_text_;
    float tip_x_ = 0, tip_y_ = 0;
    struct Model;
    std::unique_ptr<Model> model_;  // the data model handle (RmlUi type kept out of this header)
};

}  // namespace aeternum::ui_rml

// RmlUi prototype in the game (docs/rmlui-evaluation.md): the official RmlUi
// SDL platform and OpenGL 3 renderer on the window and context of AETERNUM,
// drawn over the map. Off unless asked for (--rmlui, key F7, script "rml on").
// Without AETERNUM_WITH_RMLUI the functions below only say it is not built.

#include "app/application.hpp"

#include <cstdlib>
#include <iostream>

#include "render/gl.hpp"

#if AETERNUM_WITH_RMLUI
#include <RmlUi/Core.h>
#include <RmlUi_Platform_SDL.h>
#include <RmlUi_Renderer_GL3.h>

#include <cstdio>

#include "heraldry/heraldry.hpp"
#include "ui_rml/rml_ui.hpp"

namespace {
// Framebuffer the renderer composes into at the end of a frame (the window, or
// the offscreen target of a screenshot): read by the patched EndFrame of
// RmlUi_Renderer_GL3.cpp, see cmake/AeternumDependencies.cmake.
unsigned int g_output_framebuffer = 0;
}  // namespace

unsigned int aeternum_rmlui_output_framebuffer() { return g_output_framebuffer; }
#endif

namespace aeternum::app {

#if AETERNUM_WITH_RMLUI

namespace {

// The official renderer reads only TGA images: PNG and JPEG (the emblems) are
// decoded here with the decoder the game already uses, and premultiplied as
// RmlUi expects.
class Gl3Renderer final : public RenderInterface_GL3 {
public:
    Rml::TextureHandle LoadTexture(Rml::Vector2i& dimensions, const Rml::String& source) override {
        std::string error;
        auto image = heraldry::decode_image(std::filesystem::path(std::u8string(source.begin(), source.end())), error);  // RmlUi paths are UTF-8
        if (!image) {
            Rml::Log::Message(Rml::Log::LT_WARNING, "AETERNUM: cannot read %s: %s", source.c_str(), error.c_str());
            return 0;
        }
        for (std::size_t i = 0; i + 3 < image->rgba.size(); i += 4) {
            const unsigned a = image->rgba[i + 3];
            for (std::size_t k = 0; k < 3; ++k) image->rgba[i + k] = static_cast<std::uint8_t>(image->rgba[i + k] * a / 255);
        }
        dimensions = Rml::Vector2i(image->width, image->height);
        ++textures_loaded;
        return GenerateTexture({image->rgba.data(), image->rgba.size()}, dimensions);
    }
    int textures_loaded = 0;
};

}  // namespace

struct RmlPrototype {
    std::unique_ptr<SystemInterface_SDL> system;
    std::unique_ptr<Gl3Renderer> renderer;
    ui_rml::RmlUiManager manager;
    // What the view was built from: rebuilt only when one of these changes.
    struct Stamp {
        int today = 0;
        std::size_t log = 0;
        bool paused = true;
        int speed = 0;
        std::string selected;
        bool operator==(const Stamp&) const = default;
    };
    Stamp stamp;
    bool stamp_valid = false;
    double last_frame_ms = 0;  // update + render of the last frame
};

bool Application::rml_start(std::string& error) {
    if (rml_) return true;
    // The renderer has its own OpenGL loader (glad, in RmlUi_Include_GL3.h), apart
    // from render/gl.hpp: it must load before the renderer compiles its shaders.
    Rml::String message;
    if (!RmlGL3::Initialize(&message)) {
        error = "RmlUi: " + message;
        return false;
    }
    std::unique_ptr<RmlPrototype, RmlPrototypeDeleter> p(new RmlPrototype);
    p->system = std::make_unique<SystemInterface_SDL>(window_);
    p->renderer = std::make_unique<Gl3Renderer>();
    if (!*p->renderer) {
        p.reset();
        RmlGL3::Shutdown();
        error = "RmlUi: the OpenGL 3 renderer could not be created (shaders)";
        return false;
    }
    const int w = camera_->viewport_width(), h = camera_->viewport_height();
    p->renderer->SetViewport(w, h);
    ui_rml::RmlUiConfig config;
    config.document = options_.root / "assets/ui/rml/prototype.rml";
    config.fonts = {options_.root / "assets/fonts/IMFeENrm28P.ttf", options_.root / "assets/fonts/IMFeENsc28P.ttf"};
    config.width = w;
    config.height = h;
    config.dp_ratio = pixel_scale_;
    if (error = p->manager.init(*p->renderer, *p->system, config); !error.empty()) {
        p.reset();
        RmlGL3::Shutdown();
        return false;
    }
    p->manager.set_action_handler([this](const std::string& action) { rml_action(action); });
    std::cout << "RmlUi " << Rml::GetVersion() << ": prototype on (" << message << ")\n";
    rml_ = std::move(p);
    return true;
}

void Application::rml_stop() {
    if (!rml_) return;
    rml_.reset();  // the manager first, then the renderer: RmlUi releases its textures through it
    rml_panel_box_ = game::ScreenBox{0, 0, 0, 0};
    RmlGL3::Shutdown();
    std::cout << "RmlUi: prototype off\n";
}

// Members are destroyed in reverse order: manager, renderer, system interface.
void RmlPrototypeDeleter::operator()(RmlPrototype* p) const { delete p; }

bool Application::rml_active() const { return rml_ != nullptr && shell_.scene() == Scene::Map && shell_.pages().empty() && !editing(); }

float Application::rml_bar_height() const { return 47.0f * pixel_scale_; }

// The buttons of the prototype go through the same interfaces as the keys.
void Application::rml_action(const std::string& action) {
    if (action == "pause") {
        clock_.toggle_pause();
    } else if (action.rfind("speed:", 0) == 0) {
        clock_.set_speed(std::atoi(action.c_str() + 6));
    } else if (action == "close") {
        has_selection_ = false;
        close_state_card();
    }
    if (rml_) rml_->stamp_valid = false;
}

bool Application::rml_handle(const SDL_Event& event) {
    if (!rml_active()) return false;
    ui_rml::RmlUiManager& m = rml_->manager;
    const int mods = RmlSDL::GetKeyModifierState();
    switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION:
            // The motion always reaches the map too (a drag goes on over a panel);
            // the map only drops its hover when the cursor is on the UI.
            m.mouse_move(static_cast<int>(event.motion.x * pixel_scale_), static_cast<int>(event.motion.y * pixel_scale_), mods);
            return false;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            return m.mouse_down(RmlSDL::ConvertMouseButton(event.button.button), mods);
        case SDL_EVENT_MOUSE_BUTTON_UP:
            return m.mouse_up(RmlSDL::ConvertMouseButton(event.button.button), mods);
        case SDL_EVENT_MOUSE_WHEEL:
            return m.mouse_wheel(-event.wheel.y, mods);
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
        case SDL_EVENT_TEXT_INPUT: {
            // Keys reach the map unless an element of the UI stops them (none does yet).
            SDL_Event copy = event;
            return !RmlSDL::InputEventHandler(m.context(), window_, copy);
        }
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            m.context()->ProcessMouseLeave();
            return false;
        default:
            return false;
    }
}

bool Application::rml_over_ui() const { return rml_active() && rml_->manager.over_ui(); }

void Application::rml_resize() {
    if (!rml_) return;
    const int w = camera_->viewport_width(), h = camera_->viewport_height();
    rml_->renderer->SetViewport(w, h);
    rml_->manager.resize(w, h, pixel_scale_);
}

void Application::rml_frame() {
    rml_panel_box_ = game::ScreenBox{0, 0, 0, 0};
    if (!rml_active() || !sim_) return;
    const Uint64 t0 = SDL_GetTicksNS();
    const std::string selected = state_.open ? state_.owner : std::string{};
    const RmlPrototype::Stamp now{sim_->state().today, sim_->state().log.size(), clock_.paused(), clock_.speed(), selected};
    if (!rml_->stamp_valid || !(now == rml_->stamp)) {
        ui_rml::HudSources in;
        in.state = &sim_->state();
        in.economy = economy_rules_ ? &*economy_rules_ : nullptr;
        in.military = military_rules_ ? &*military_rules_ : nullptr;
        in.clock = &clock_;
        in.selected = selected;
        const std::string tag = selected.empty() ? sim_->state().player : selected;
        if (const world::Nation* n = tag.empty() ? nullptr : sim_->state().campaign.nation(tag)) {
            const game::CardSymbol symbol = game::card_symbol(heraldry_ ? &*heraldry_ : nullptr, n->entity_id);
            if (symbol.present) in.emblem = (options_.root / symbol.file).generic_string();
        }
        rml_->manager.set_view(ui_rml::make_hud_view(in));
        rml_->manager.set_panel_open(state_.open);
        rml_->stamp = now;
        rml_->stamp_valid = true;
    }
    rml_->manager.update();
    // The panel as laid out now: the map labels of the next frame keep clear of it.
    if (Rml::Element* panel = rml_->manager.document() ? rml_->manager.document()->GetElementById("panel") : nullptr; panel && panel->IsVisible()) {
        const Rml::Vector2f at = panel->GetAbsoluteOffset(Rml::BoxArea::Border), size = panel->GetBox().GetSize(Rml::BoxArea::Border);
        rml_panel_box_ = game::ScreenBox{at.x, at.y, at.x + size.x, at.y + size.y};
    }
    // Compose into whatever is bound now: the window, or a screenshot target.
    gl::GLint bound = 0;
    gl::GetIntegerv(0x8CA6 /* GL_DRAW_FRAMEBUFFER_BINDING */, &bound);
    g_output_framebuffer = static_cast<unsigned int>(bound);
    rml_->renderer->BeginFrame();
    rml_->manager.render();
    rml_->renderer->EndFrame();
    rml_->last_frame_ms = static_cast<double>(SDL_GetTicksNS() - t0) / 1e6;
}

std::string Application::rml_status() const {
    if (!rml_) return "off";
    char buf[160];
    std::snprintf(buf, sizeof buf, "on, %d x %d px, dp %.2f, last frame %.3f ms, %d images loaded, tab %s, tooltip \"%s\"",
                  camera_->viewport_width(), camera_->viewport_height(), static_cast<double>(pixel_scale_), rml_->last_frame_ms,
                  rml_->renderer->textures_loaded, rml_->manager.tab().c_str(), rml_->manager.tooltip_text().substr(0, 40).c_str());
    return buf;
}

std::string Application::rml_reload() { return rml_ ? rml_->manager.reload() : std::string("RmlUi: not running"); }

bool Application::rml_element_centre(const std::string& selector, float& x, float& y) {
    if (!rml_active() || rml_->manager.document() == nullptr) return false;
    rml_frame();  // the view of the current state (a selection may have just changed), laid out
    Rml::Element* e = rml_->manager.document()->QuerySelector(selector);
    if (e == nullptr || !e->IsVisible()) return false;
    const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border) + e->GetBox().GetSize(Rml::BoxArea::Border) * 0.5f;
    x = at.x / pixel_scale_;  // window coordinates, as SDL reports the mouse
    y = at.y / pixel_scale_;
    return true;
}

#else  // AETERNUM_WITH_RMLUI

struct RmlPrototype {};
void RmlPrototypeDeleter::operator()(RmlPrototype* p) const { delete p; }
bool Application::rml_start(std::string& error) {
    error = "RmlUi not built (configure with -DAETERNUM_WITH_RMLUI=ON)";
    return false;
}
void Application::rml_stop() {}
bool Application::rml_active() const { return false; }
float Application::rml_bar_height() const { return 0; }
void Application::rml_action(const std::string&) {}
bool Application::rml_handle(const SDL_Event&) { return false; }
bool Application::rml_over_ui() const { return false; }
void Application::rml_resize() {}
void Application::rml_frame() {}
std::string Application::rml_status() const { return "not built"; }
std::string Application::rml_reload() { return "RmlUi not built"; }
bool Application::rml_element_centre(const std::string&, float&, float&) { return false; }

#endif  // AETERNUM_WITH_RMLUI

}  // namespace aeternum::app

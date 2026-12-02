#include "common/shell.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <numeric>

#include "geo/projection.hpp"
#include "map/lod.hpp"
#include "render/gl.hpp"
#include "world/world_map_io.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#endif

namespace ui22 {

namespace {
void* gl_proc(const char* name) { return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name)); }
using FinishFn = void (*)();
FinishFn gl_finish = nullptr;
std::unique_ptr<geo::Projection> g_projection;
std::optional<world::WorldMap> g_world;
}  // namespace

std::size_t private_bytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof pmc)) return pmc.PrivateUsage;
#endif
    return 0;
}

Options parse_options(int argc, char** argv) {
    Options o;
    o.root = std::filesystem::current_path();
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--root") o.root = next();
        else if (a == "--size") { const std::string v = next(); std::sscanf(v.c_str(), "%dx%d", &o.width, &o.height); }
        else if (a == "--hidden") o.hidden = true;
        else if (a == "--display-scale") o.display_scale = std::stof(next());
        else if (a == "--scale") o.user_scale = std::stof(next());
        else if (a == "--lang") o.lang = next();
        else if (a == "--font") o.font = next();
        else if (a == "--shot") { o.shot = next(); o.hidden = true; }
        else if (a == "--test") { o.test = true; o.hidden = true; }
        else if (a == "--measure") { o.measure_frames = std::stoi(next()); o.hidden = true; }
        else if (a == "--modal") o.modal = true;
        else if (a == "--no-ui") o.no_ui = true;
        else std::cerr << "unknown option " << a << "\n";
    }
    o.root = std::filesystem::absolute(o.root).lexically_normal();  // RmlUi resolves relative paths against the document
    return o;
}

std::filesystem::path Shell::font_ui() const {
    return options_.root / (options_.font == "plex" ? "prototype/ui22/fonts/IBMPlexSans-Regular.ttf" : "prototype/ui22/fonts/SourceSans3-Regular.ttf");
}
std::filesystem::path Shell::font_ui_bold() const {
    return options_.root / (options_.font == "plex" ? "prototype/ui22/fonts/IBMPlexSans-SemiBold.ttf" : "prototype/ui22/fonts/SourceSans3-Semibold.ttf");
}
double Shell::seconds() const { return static_cast<double>(SDL_GetTicksNS()) / 1e9; }

void Shell::reload_strings() {
    if (std::string e = strings_.load(options_.root / "assets/localization", model_.lang); !e.empty()) std::cerr << "strings: " << e << "\n";
}

bool Shell::open_window(std::string& error) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        error = SDL_GetError();
        return false;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);  // RmlUi clips with the stencil
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (options_.hidden) flags |= SDL_WINDOW_HIDDEN;
    // A simulated display scale (Windows at 150%, a 4K screen): the window has that many more pixels per unit of layout.
    const float sim = options_.display_scale > 0 ? options_.display_scale : 1.0f;
    window_ = SDL_CreateWindow("AETERNUM UI 2.2", static_cast<int>(options_.width * sim), static_cast<int>(options_.height * sim), flags);
    if (window_ == nullptr) {
        error = SDL_GetError();
        return false;
    }
    context_ = SDL_GL_CreateContext(window_);
    if (context_ == nullptr) {
        error = SDL_GetError();
        return false;
    }
    SDL_GL_SetSwapInterval(options_.measure_frames > 0 || options_.hidden ? 0 : 1);
    if (std::string missing = gl::load(&gl_proc); !missing.empty()) {
        error = "GL: " + missing;
        return false;
    }
    gl_finish = reinterpret_cast<FinishFn>(SDL_GL_GetProcAddress("glFinish"));
    int pw = 0, ph = 0, ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(window_, &pw, &ph);
    SDL_GetWindowSize(window_, &ww, &wh);
    width_ = pw;
    height_ = ph;
    pixel_scale_ = ww > 0 ? static_cast<float>(pw) / static_cast<float>(ww) : 1.0f;
    // The OS content scale (SDL_GetWindowDisplayScale = pixel density x content scale), or the simulated one.
    display_scale_ = options_.display_scale > 0 ? options_.display_scale : std::max(0.5f, SDL_GetWindowDisplayScale(window_));
    return true;
}

bool Shell::load_map(std::string& error) {
    g_world = world::read_world_map(options_.root / "data/geo/build/world.aegeo", error);
    if (!g_world) return false;
    g_projection = geo::make_default_projection();
    renderer_ = std::make_unique<render::MapRenderer>();
    if (error = renderer_->upload(*g_world, *g_projection); !error.empty()) return false;
    camera_ = std::make_unique<map::Camera>(g_projection->world_width(), g_projection->min_y(), g_projection->max_y());
    camera_->set_viewport(width_, height_);
    camera_->set_pixels_per_unit(9.0 * pixel_scale_);
    camera_->set_center(g_projection->forward(geo::LonLat{14.0, 44.5}));
    return true;
}

void Shell::draw_map() {
    gl::Viewport(0, 0, width_, height_);
    gl::ClearColor(0.07f, 0.11f, 0.14f, 1.0f);
    gl::Clear(gl::kColorBufferBit | gl::kDepthBufferBit);
    render::FrameOptions fo;
    fo.mode = render::MapMode::Physical;
    fo.detail = map::choose_detail(camera_->pixels_per_unit() / pixel_scale_);
    renderer_->render(*camera_, fo);
}

void Shell::handle_map(const SDL_Event& e) {
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) ++model_.map_clicks;
    if (e.type == SDL_EVENT_MOUSE_WHEEL) {
        ++model_.map_wheels;
        camera_->zoom_at(geo::Vec2{e.wheel.mouse_x * pixel_scale_, e.wheel.mouse_y * pixel_scale_}, std::pow(1.2, e.wheel.y));
    }
}

bool Shell::pump(Backend& backend) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT) return false;
        if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
            int ww = 0, wh = 0;
            SDL_GetWindowSizeInPixels(window_, &width_, &height_);
            SDL_GetWindowSize(window_, &ww, &wh);
            pixel_scale_ = ww > 0 ? static_cast<float>(width_) / static_cast<float>(ww) : 1.0f;
            camera_->set_viewport(width_, height_);
            backend.resize();
            continue;
        }
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_L && !model_.modal) {  // language, a key of the prototype
            model_.act("lang");
            reload_strings();
            backend.strings_changed();
            continue;
        }
        if (!backend.handle(e)) handle_map(e);
    }
    return true;
}

void Shell::render_frame(Backend& backend, bool ui) {
    draw_map();
    if (ui) backend.frame();
}

bool Shell::write_bmp(const std::string& file) {
    std::vector<std::uint8_t> px(static_cast<std::size_t>(width_) * height_ * 4);
    gl::PixelStorei(gl::kPackAlignment, 1);
    gl::ReadPixels(0, 0, width_, height_, gl::kRgba, gl::kUnsignedByte, px.data());
    std::filesystem::create_directories(std::filesystem::path(file).parent_path());
    std::ofstream out(file, std::ios::binary);
    if (!out) return false;
    const std::uint32_t row = static_cast<std::uint32_t>(width_) * 3, pad = (4 - row % 4) % 4, size = 54 + (row + pad) * height_;
    std::uint8_t h[54] = {'B', 'M'};
    auto put = [&](int at, std::uint32_t v, int n) { for (int i = 0; i < n; ++i) h[at + i] = static_cast<std::uint8_t>(v >> (8 * i)); };
    put(2, size, 4); put(10, 54, 4); put(14, 40, 4); put(18, width_, 4); put(22, height_, 4); put(26, 1, 2); put(28, 24, 2);
    out.write(reinterpret_cast<const char*>(h), 54);
    std::vector<std::uint8_t> line(row + pad, 0);
    for (int y = 0; y < height_; ++y) {  // BMP rows go bottom-up, as glReadPixels returns them
        for (int x = 0; x < width_; ++x) {
            const std::uint8_t* p = &px[(static_cast<std::size_t>(y) * width_ + x) * 4];
            line[x * 3] = p[2]; line[x * 3 + 1] = p[1]; line[x * 3 + 2] = p[0];
        }
        out.write(reinterpret_cast<const char*>(line.data()), static_cast<std::streamsize>(line.size()));
    }
    return true;
}

void Shell::push_move(float x, float y) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = SDL_GetWindowID(window_);
    e.motion.x = x / pixel_scale_;
    e.motion.y = y / pixel_scale_;
    SDL_PushEvent(&e);
}
void Shell::push_mouse(float x, float y, int button, bool down) {
    push_move(x, y);
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.windowID = SDL_GetWindowID(window_);
    e.button.button = static_cast<Uint8>(button);
    e.button.down = down;
    e.button.clicks = 1;
    e.button.x = x / pixel_scale_;
    e.button.y = y / pixel_scale_;
    SDL_PushEvent(&e);
}
void Shell::push_wheel(float x, float y, float dy) {
    push_move(x, y);
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.windowID = SDL_GetWindowID(window_);
    e.wheel.y = dy;
    e.wheel.integer_y = static_cast<Sint32>(dy);
    e.wheel.mouse_x = x / pixel_scale_;
    e.wheel.mouse_y = y / pixel_scale_;
    SDL_PushEvent(&e);
}
void Shell::push_key(SDL_Keycode key) {
    for (const bool down : {true, false}) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.windowID = SDL_GetWindowID(window_);
        e.key.key = key;
        e.key.scancode = SDL_GetScancodeFromKey(key, nullptr);
        e.key.down = down;
        SDL_PushEvent(&e);
    }
}
void Shell::frames(Backend& backend, int n) {
    for (int i = 0; i < n; ++i) {
        if (!pump(backend)) return;
        render_frame(backend, true);
        SDL_GL_SwapWindow(window_);
    }
}

// The same script for both implementations: real SDL events through the same path as a user's.
int Shell::run_test(Backend& b) {
    int failed = 0, passed = 0;
    auto check = [&](const std::string& name, bool ok, const std::string& detail = {}) {
        (ok ? passed : failed)++;
        std::cout << (ok ? "ok   " : "FAIL ") << name << (detail.empty() ? "" : "  [" + detail + "]") << "\n";
    };
    auto rect = [&](const std::string& id) {
        auto r = b.rect_of(id);
        if (!r) std::cout << "     (no element " << id << ")\n";
        return r.value_or(Rect{-100, -100, 1, 1});
    };
    auto click = [&](Rect r) { push_mouse(r.cx(), r.cy(), SDL_BUTTON_LEFT, true); push_mouse(r.cx(), r.cy(), SDL_BUTTON_LEFT, false); frames(b, 3); };
    frames(b, 5);
    // A point of the map that no element covers.
    const float mx = static_cast<float>(width_) * 0.30f, my = static_cast<float>(height_) * 0.62f;
    bool free_point = true;
    for (const char* id : {"hud", "panel", "modal"}) if (auto r = b.rect_of(id); r && r->contains(mx, my)) free_point = false;
    check("a point of the map lies outside every element", free_point);

    const bool paused = model_.paused;
    int clicks = model_.map_clicks;
    click(rect("hud.pause"));
    check("click on Pause: pause toggled, the map did not get the click", model_.paused != paused && model_.map_clicks == clicks);
    click(rect("hud.speed.4"));
    check("click on speed 4: speed is 4", model_.speed == 4, "speed " + std::to_string(model_.speed));
    const Rect body = rect("panel.header");
    clicks = model_.map_clicks;
    push_mouse(body.x + body.w - 6, body.y + body.h - 6, SDL_BUTTON_LEFT, true);
    push_mouse(body.x + body.w - 6, body.y + body.h - 6, SDL_BUTTON_LEFT, false);
    frames(b, 3);
    check("click on an empty part of the panel: the map does not get it", model_.map_clicks == clicks);
    push_mouse(mx, my, SDL_BUTTON_LEFT, true);
    push_mouse(mx, my, SDL_BUTTON_LEFT, false);
    frames(b, 3);
    check("click on the map: the map gets it", model_.map_clicks == clicks + 1);
    click(rect("panel.tab.1"));
    const Rect list = rect("panel.list");
    const int wheels = model_.map_wheels;
    const float scroll0 = model_.scroll;
    push_wheel(list.cx(), list.cy(), -3);
    frames(b, 4);
    check("wheel over the list: the list scrolls, the map does not zoom", model_.scroll > scroll0 && model_.map_wheels == wheels, "scroll " + std::to_string(model_.scroll));
    push_wheel(mx, my, 1);
    frames(b, 2);
    check("wheel over the map: the map zooms", model_.map_wheels == wheels + 1);
    const Rect treasury = rect("hud.treasury");
    push_move(treasury.cx(), treasury.cy());
    for (const double until = seconds() + 0.6; seconds() < until;) frames(b, 1);  // real time: the tooltip delay is 0.35 s
    Rect tip;
    std::string tip_text;
    bool shown = b.tooltip(tip, tip_text);
    check("tooltip of the treasury shown inside the window", shown && tip.within(static_cast<float>(width_), static_cast<float>(height_)) && tip_text.find("45,8") != std::string::npos,
          tip_text.substr(0, 60));
    const Rect off = rect("panel.disabled");
    push_move(off.cx(), off.cy());
    for (const double until = seconds() + 0.6; seconds() < until;) frames(b, 1);
    shown = b.tooltip(tip, tip_text);
    check("a disabled button explains why on hover", shown && !tip_text.empty() && tip.within(static_cast<float>(width_), static_cast<float>(height_)), tip_text.substr(0, 60));
    clicks = model_.map_clicks;
    click(off);
    check("click on the disabled button: nothing runs, the map does not get it", model_.executed.empty() && !model_.modal && model_.map_clicks == clicks);

    click(rect("panel.disband"));
    check("Disband opens the confirmation", model_.modal);
    check("the modal body wraps inside the modal", b.modal_text_fits());
    clicks = model_.map_clicks;
    push_mouse(mx, my, SDL_BUTTON_LEFT, true);
    push_mouse(mx, my, SDL_BUTTON_LEFT, false);
    frames(b, 3);
    check("click outside the modal: the modal stays, the map does not get it", model_.modal && model_.map_clicks == clicks);
    click(rect("hud.pause"));
    check("click on the top bar under the modal: blocked", model_.paused != paused);
    push_key(SDLK_RETURN);
    frames(b, 3);
    check("Enter on the default focus (Cancel): closed, nothing executed", !model_.modal && model_.executed.empty(), "modal " + std::to_string(model_.modal) + ", executed " + std::to_string(model_.executed.size()));
    click(rect("panel.disband"));
    push_key(SDLK_TAB);
    frames(b, 2);
    push_key(SDLK_RETURN);
    frames(b, 3);
    check("Tab then Enter: Confirm runs the action", !model_.modal && model_.executed.size() == 1, "modal " + std::to_string(model_.modal) + ", executed " + std::to_string(model_.executed.size()));
    click(rect("panel.disband"));
    push_key(SDLK_ESCAPE);
    frames(b, 3);
    check("Esc closes the modal without running anything", !model_.modal && model_.executed.size() == 1, "modal " + std::to_string(model_.modal) + ", executed " + std::to_string(model_.executed.size()));
    click(rect("panel.disband"));
    click(rect("modal.confirm"));
    check("click on Confirm runs the action", !model_.modal && model_.executed.size() == 2, "modal " + std::to_string(model_.modal) + ", executed " + std::to_string(model_.executed.size()));

    const std::string it_tab = b.text_of("panel.tab.1");
    push_key(SDLK_L);
    frames(b, 3);
    const std::string en_tab = b.text_of("panel.tab.1");
    check("language switch it -> en", it_tab == "Economia" && en_tab == "Economy", it_tab + " -> " + en_tab);
    push_key(SDLK_L);
    frames(b, 3);
    check("no key is missing in either language", strings_.missing().empty(), std::to_string(strings_.missing().size()) + " missing");

    const int tabs = 5;
    check("every tab reachable at this size (inline + overflow)", b.tabs_inline() + b.tabs_in_overflow() == tabs,
          std::to_string(b.tabs_inline()) + " inline, " + std::to_string(b.tabs_in_overflow()) + " in overflow");
    SDL_SetWindowSize(window_, 1280, 720);
    frames(b, 6);
    check("at 1280x720 every tab still reachable", b.tabs_inline() + b.tabs_in_overflow() == tabs,
          std::to_string(b.tabs_inline()) + " inline, " + std::to_string(b.tabs_in_overflow()) + " in overflow");
    for (const char* id : {"hud", "panel"}) {
        const Rect r = rect(id);
        check(std::string("at 1280x720 ") + id + " inside the window", r.within(static_cast<float>(width_), static_cast<float>(height_)));
    }
    std::cout << "\n" << b.name() << ": " << passed << " passed, " << failed << " failed\n";
    return failed ? 1 : 0;
}

int Shell::run_measure(Backend& b) {
    // Warm-up, then N frames: the UI's own cost measured between two glFinish, so the GPU work is in it.
    frames(b, 30);
    std::vector<double> ui_ms, frame_ms;
    for (int i = 0; i < options_.measure_frames; ++i) {
        if (!pump(b)) break;
        const double f0 = seconds();
        draw_map();
        if (gl_finish) gl_finish();
        const double t0 = seconds();
        if (!options_.no_ui) b.frame();
        if (gl_finish) gl_finish();
        const double t1 = seconds();
        SDL_GL_SwapWindow(window_);
        ui_ms.push_back((t1 - t0) * 1000.0);
        frame_ms.push_back((t1 - f0) * 1000.0);
        if (i % 50 == 0) model_.paused = !model_.paused;  // something changes now and then, as in a game
    }
    auto stats = [](std::vector<double> v) {
        std::sort(v.begin(), v.end());
        const double mean = std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size());
        return std::pair{mean, v[static_cast<std::size_t>(0.95 * static_cast<double>(v.size() - 1))]};
    };
    const auto [ui_mean, ui_p95] = stats(ui_ms);
    const auto [fr_mean, fr_p95] = stats(frame_ms);
    std::printf("measure %s%s: %zu frames at %dx%d: UI mean %.3f ms, p95 %.3f ms; whole frame (map + UI) mean %.3f ms, p95 %.3f ms\n", b.name().c_str(), options_.no_ui ? " (map only)" : "", ui_ms.size(), width_, height_,
                ui_mean, ui_p95, fr_mean, fr_p95);
    return 0;
}

int Shell::run(Backend& backend) {
    std::string error;
    if (!open_window(error) || !load_map(error)) {
        std::cerr << "ui22: " << error << "\n";
        return 2;
    }
    model_.lang = options_.lang;
    model_.rows = sample_rows();
    model_.emblem = (options_.root / "assets/heraldry/venezia/flag.png").generic_string();
    reload_strings();
    const std::size_t before = private_bytes();
    const double t0 = seconds();
    if (error = backend.init(*this); !error.empty()) {
        std::cerr << "ui22: " << backend.name() << ": " << error << "\n";
        return 2;
    }
    const double init_ms = (seconds() - t0) * 1000.0;
    std::printf("%s: %dx%d drawable, pixel scale %.2f, display scale %.2f, user scale %.2f, effective scale %.2f; init %.1f ms\n", backend.name().c_str(), width_, height_,
                static_cast<double>(pixel_scale_), static_cast<double>(display_scale_), static_cast<double>(options_.user_scale), static_cast<double>(scale()), init_ms);
    if (options_.modal) model_.modal = true;
    int code = 0;
    if (options_.test) code = run_test(backend);
    else if (options_.measure_frames > 0) code = run_measure(backend);
    else if (!options_.shot.empty()) {
        frames(backend, 4);
        if (options_.modal) model_.modal = true;
        for (int i = 0; i < 3; ++i) { pump(backend); render_frame(backend, true); if (i < 2) SDL_GL_SwapWindow(window_); }
        code = write_bmp(options_.shot) ? 0 : 3;
        std::cout << "shot " << options_.shot << "\n";
    } else {
        while (pump(backend)) {
            render_frame(backend, true);
            SDL_GL_SwapWindow(window_);
        }
    }
    const std::size_t after = private_bytes();
    std::printf("%s: private memory %.1f MB before the UI, %.1f MB at the end (+%.1f MB)\n", backend.name().c_str(), before / 1048576.0, after / 1048576.0,
                (static_cast<double>(after) - static_cast<double>(before)) / 1048576.0);
    backend.shutdown();
    renderer_.reset();
    SDL_GL_DestroyContext(context_);
    SDL_DestroyWindow(window_);
    SDL_Quit();
    return code;
}

}  // namespace ui22

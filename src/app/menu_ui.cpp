// Main menu (docs/main-menu.md): the first scene of the game. Layout,
// navigation and animation timing come from game/main_menu.*; this file draws
// them with the overlay of the map renderer and turns SDL events into menu
// actions. The pages that open from the menu are drawn here too.

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numbers>
#include <sstream>

#include <nlohmann/json.hpp>

#include "app/application.hpp"
#include "app/version.hpp"
#include "game/politics.hpp"
#include "sources/parse.hpp"

namespace aeternum::app {

namespace {

constexpr render::Rgba kWall{13, 10, 8, 255};
constexpr render::Rgba kGold{198, 162, 92, 255};
constexpr render::Rgba kGoldBright{240, 208, 136, 255};
constexpr render::Rgba kGoldDim{122, 96, 56, 255};
constexpr render::Rgba kNavy{17, 30, 56, 238};
constexpr render::Rgba kButton{12, 10, 9, 196};
constexpr render::Rgba kPanel{15, 12, 10, 236};
constexpr render::Rgba kText{234, 224, 198, 255};
constexpr render::Rgba kTextDim{172, 156, 122, 255};
constexpr render::Rgba kWarn{214, 120, 96, 255};

constexpr std::array<std::pair<int, int>, 3> kWindowSizes{{{1366, 768}, {1600, 900}, {1920, 1080}}};
constexpr int kOptionRows = 9;
constexpr int kVolumeRow = 8;
constexpr const char* kAutosaveNames[] = {"Disattivato", "Ogni mese", "Ogni 6 mesi", "Ogni anno"};

render::Rgba fade(render::Rgba c, float alpha) {
    c.a = static_cast<std::uint8_t>(std::clamp(static_cast<float>(c.a) * alpha, 0.0f, 255.0f));
    return c;
}

render::Rgba mix(render::Rgba a, render::Rgba b, float t) {
    auto m = [t](std::uint8_t x, std::uint8_t y) {
        return static_cast<std::uint8_t>(std::lround(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t));
    };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}

// Same scale as the menu layout, so pages and menu grow together.
float page_scale(int width, int height) {
    return game::layout_main_menu(static_cast<float>(width), static_cast<float>(height), 0, 0, 0).scale;
}

bool inside(const game::ScreenBox& b, float x, float y) { return x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1; }

std::string read_text(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream b;
    b << in.rdbuf();
    return b.str();
}

game::MenuScreen screen_named(const std::string& name) {
    using game::MenuScreen;
    const std::pair<const char*, MenuScreen> names[] = {
        {"main", MenuScreen::Main},          {"new_game", MenuScreen::NewGame}, {"load", MenuScreen::LoadGame},
        {"multiplayer", MenuScreen::Multiplayer}, {"options", MenuScreen::Options}, {"encyclopedia", MenuScreen::Encyclopedia},
        {"mods", MenuScreen::Mods},          {"credits", MenuScreen::Credits},  {"quit", MenuScreen::QuitConfirm}};
    for (const auto& [n, s] : names)
        if (name == n) return s;
    return MenuScreen::Main;
}

}  // namespace

// --- assets and scene ------------------------------------------------------------------

void Application::load_menu_assets() {
    logo_font_ = std::make_unique<render::FontAtlas>();
    if (const std::string e = logo_font_->load(options_.root / "assets/fonts/IMFeENsc28P.ttf", 96.0f); !e.empty())
        std::cerr << "menu: " << e << " (title drawn with the map font)\n";
    // Background picture: optional. Without it the menu stands on the dark wall.
    const auto dir = options_.root / "assets/ui/main_menu";
    std::string error;
    if (const auto image = heraldry::decode_image(dir / "background.jpg", error)) {
        menu_background_ = render::MapRenderer::create_image_texture(image->width, image->height, image->rgba.data());
        menu_background_w_ = image->width;
        menu_background_h_ = image->height;
    } else {
        std::cerr << "menu: background not loaded (" << error << "): the menu is drawn on the plain wall\n";
    }
    const auto meta = nlohmann::json::parse(read_text(dir / "background.json"), nullptr, false);
    if (!meta.is_discarded() && meta.is_object()) menu_background_credit_ = meta.value("credit", std::string{});
    geo::IssueLog log;
    links_ = game::load_project_links(options_.root / "data/config/links.json", log);
    for (const geo::Issue& issue : log.items()) std::cerr << "menu: " << issue.message << "\n";
    credits_ = game::parse_markdown_tables(read_text(options_.root / "THIRD_PARTY.md"));
    for (std::size_t i = 0; i < kWindowSizes.size(); ++i)
        if (kWindowSizes[i].first == options_.width) window_size_index_ = static_cast<int>(i);
}

void Application::open_menu() {
    std::cout << "menu opened" << (game_started_ ? " (game in progress)" : "") << std::endl;
    scene_ = Scene::Menu;
    menu_ = game::MainMenu{};
    menu_anim_.restart();
    menu_last_ticks_ = 0;
    dragging_ = false;
    menu_notice_.clear();
}

// --- drawing -----------------------------------------------------------------------------

void Application::draw_menu() {
    const Uint64 now = SDL_GetTicksNS();
    const double dt = menu_last_ticks_ == 0 ? 0.0 : std::min(static_cast<double>(now - menu_last_ticks_) / 1e9, 0.1);
    menu_last_ticks_ = now;
    menu_anim_.advance(dt, menu_.focus, menu_.screen != game::MenuScreen::Main);

    const int vw = camera_->viewport_width(), vh = camera_->viewport_height();
    const float w = static_cast<float>(vw), h = static_cast<float>(vh);
    gl::Viewport(0, 0, vw, vh);
    gl::ClearColor(static_cast<float>(kWall.r) / 255.0f, static_cast<float>(kWall.g) / 255.0f, static_cast<float>(kWall.b) / 255.0f, 1.0f);
    gl::Clear(gl::kColorBufferBit);
    // The map pass normally sets blending; the menu draws without it, so set it here.
    gl::Enable(gl::kBlend);
    gl::BlendFunc(gl::kSrcAlpha, gl::kOneMinusSrcAlpha);
    renderer_->begin_overlay(vw, vh);
    menu_hits_.clear();
    emblem_loads_left_ = 4;  // emblems of the state lists: a few decodes per frame, as on the map

    const game::MainMenuLayout l = game::layout_main_menu(w, h, menu_background_w_, menu_background_h_, links_.size());
    const float s = l.scale, a = menu_anim_.intro;
    // 1. The room: picture on the right, dark wall on the left fading into it.
    if (menu_background_) {
        renderer_->overlay_image(menu_background_, l.background.x0, l.background.y0, l.background.x1 - l.background.x0,
                                 l.background.y1 - l.background.y0, 0.35f + 0.65f * a);
        renderer_->flush_overlay();
        renderer_->overlay_rect(0, 0, std::max(l.blend_x0, 0.0f), h, kWall);
        // The wall fades into the picture: two smooth steps read as a soft shadow, not a band.
        const float mid = l.blend_x0 + (l.blend_x1 - l.blend_x0) * 0.45f;
        const render::Rgba solid = kWall, half = fade(kWall, 0.55f), clear = fade(kWall, 0.0f);
        renderer_->overlay_gradient(l.blend_x0, 0, mid - l.blend_x0, h, solid, half, half, solid);
        renderer_->overlay_gradient(mid, 0, l.blend_x1 - mid, h, half, clear, clear, half);
        // Low shade so the footer reads over the table.
        renderer_->overlay_gradient(0, h * 0.8f, w, h * 0.2f, clear, clear, fade(kWall, 0.6f), fade(kWall, 0.6f));
    }
    // 2. Title.
    draw_menu_logo(l, a);
    // 3. Entries: they arrive one after the other (time based), then react to focus.
    const auto& entries = game::main_menu_entries();
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const float arrive = menu_anim_.arrival(i);
        const float ea = a * arrive, hl = menu_anim_.highlight[i];
        const float dx = (1.0f - arrive * (2 - arrive)) * -18.0f * s;
        game::ScreenBox b = l.buttons[i];
        b.x0 += dx;
        b.x1 += dx;
        const float bw = b.x1 - b.x0, bh = b.y1 - b.y0, cy = (b.y0 + b.y1) * 0.5f;
        if (hl > 0.01f) {  // discreet light around the focused entry
            for (int k = 3; k >= 1; --k) {
                const float g = static_cast<float>(k) * 2.5f * s;
                renderer_->overlay_rect(b.x0 - g, b.y0 - g, bw + 2 * g, bh + 2 * g, fade(kGold, ea * hl * 0.05f));
            }
        }
        renderer_->overlay_rect(b.x0, b.y0, bw, bh, fade(mix(kButton, kNavy, hl), ea));
        const render::Rgba edge = fade(mix(kGoldDim, kGoldBright, hl), ea);
        const float t = (1.0f + 0.6f * hl) * s;
        renderer_->overlay_rect(b.x0, b.y0, bw, t, edge);
        renderer_->overlay_rect(b.x0, b.y1 - t, bw, t, edge);
        renderer_->overlay_rect(b.x0, b.y0, t, bh, edge);
        renderer_->overlay_rect(b.x1 - t, b.y0, t, bh, edge);
        if (hl > 0.01f) {  // pointed ends of the selected entry, as in the reference
            const float p = 9.0f * s * hl;
            renderer_->overlay_triangle(b.x0 - p, cy, b.x0, cy - p, b.x0, cy + p, edge);
            renderer_->overlay_triangle(b.x1 + p, cy, b.x1, cy - p, b.x1, cy + p, edge);
        }
        // A thin rule separates the icon from the label.
        renderer_->overlay_rect(b.x0 + 78 * s, b.y0 + 12 * s, 1.0f * s, bh - 24 * s, fade(kGoldDim, ea * 0.6f));
        draw_menu_icon(entries[i].icon, b.x0 + 40 * s, cy, l.icon_size, fade(mix(kGold, kGoldBright, hl), ea));
        ui_text(std::string(entries[i].label), b.x0 + 98 * s, cy + l.label_size * 0.34f, l.label_size, fade(mix(kText, kGoldBright, hl * 0.5f), ea));
    }
    // 4. Version and the configured links.
    if (map_font_ && map_font_->loaded()) {
        renderer_->overlay_font_text(*map_font_, std::string("AETERNUM ") + kVersion, l.footer_x, l.footer_y, l.footer_size, 1.2f * s,
                                     fade(kTextDim, a));
        renderer_->overlay_font_text(*map_font_, "OPEN SOURCE GRAND STRATEGY", l.footer_x, l.footer_y + l.footer_size * 1.45f,
                                     l.footer_size * 0.92f, 1.8f * s, fade(kGoldDim, a));
        if (game_started_ && sim_ && menu_.screen == game::MenuScreen::Main)
            ui_text("Esc o F10: torna alla partita in corso (" + sim::format_it(sim_->state().date()) + ")", l.footer_x, l.footer_y - l.footer_size * 2.2f,
                    l.footer_size * 1.1f, fade(kText, a));
    }
    for (std::size_t i = 0; i < links_.size(); ++i) {
        const game::ScreenBox& b = l.links[i];
        const bool hot = link_hover_ == static_cast<int>(i);
        renderer_->overlay_rect(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0, fade(hot ? kNavy : kButton, a));
        const render::Rgba edge = fade(hot ? kGoldBright : kGoldDim, a);
        renderer_->overlay_rect(b.x0, b.y0, b.x1 - b.x0, 1.2f * s, edge);
        renderer_->overlay_rect(b.x0, b.y1 - 1.2f * s, b.x1 - b.x0, 1.2f * s, edge);
        renderer_->overlay_rect(b.x0, b.y0, 1.2f * s, b.y1 - b.y0, edge);
        renderer_->overlay_rect(b.x1 - 1.2f * s, b.y0, 1.2f * s, b.y1 - b.y0, edge);
        const std::string letter = links_[i].label.substr(0, 1);
        const float size = 22 * s;
        ui_text(letter, (b.x0 + b.x1) * 0.5f - ui_width(letter, size, true) * 0.5f, (b.y0 + b.y1) * 0.5f + size * 0.35f, size, edge, true);
        if (hot) {
            const float tw = ui_width(links_[i].label, 15 * s);
            ui_text(links_[i].label, b.x1 - tw, b.y0 - 10 * s, 15 * s, kTextDim);
        }
    }
    // 5. The open page, or the question before quitting.
    if (menu_.screen == game::MenuScreen::QuitConfirm) {
        renderer_->flush_overlay();
        draw_quit_dialog(menu_anim_.page * a);
    } else if (menu_.screen != game::MenuScreen::Main) {
        renderer_->flush_overlay();
        draw_menu_page(l, menu_anim_.page * a);
    }
    renderer_->end_overlay();
}

void Application::draw_menu_logo(const game::MainMenuLayout& l, float alpha) {
    const float s = l.scale, cx = l.compass_x, cy = l.compass_y, r = l.compass_radius;
    const float pi = std::numbers::pi_v<float>;
    const render::Rgba ring = fade(kGoldDim, alpha * 0.9f), gold = fade(kGold, alpha);
    // Rings of the compass rose behind the name.
    constexpr int kSegments = 96;
    for (int i = 0; i < kSegments; ++i) {
        const float a0 = static_cast<float>(i) / kSegments * 2 * pi, a1 = static_cast<float>(i + 1) / kSegments * 2 * pi;
        for (const auto& [rr, width] : {std::pair{r, 1.6f}, std::pair{r * 0.9f, 0.9f}, std::pair{r * 0.56f, 0.9f}}) {
            renderer_->overlay_line(cx + rr * std::cos(a0), cy + rr * std::sin(a0), cx + rr * std::cos(a1), cy + rr * std::sin(a1), width * s, ring);
        }
    }
    // Points of the rose outside the band of the name: long north and south,
    // short diagonals; nothing crosses the letters.
    for (int k = 0; k < 8; ++k) {
        if (k == 2 || k == 6) continue;  // east and west would run under the name
        const float ang = static_cast<float>(k) * pi / 4 - pi / 2;
        const bool cardinal = k % 2 == 0;
        const float base = cardinal ? r * 0.42f : r * 0.58f, len = cardinal ? r * 1.22f : r * 0.98f;
        const float half = (cardinal ? 0.085f : 0.05f) * r;
        const float bx = cx + base * std::cos(ang), by = cy + base * std::sin(ang);
        const float tx = cx + len * std::cos(ang), ty = cy + len * std::sin(ang);
        const float lx = bx + half * std::cos(ang - pi / 2), ly = by + half * std::sin(ang - pi / 2);
        const float rx = bx + half * std::cos(ang + pi / 2), ry = by + half * std::sin(ang + pi / 2);
        renderer_->overlay_triangle(bx, by, lx, ly, tx, ty, cardinal ? gold : fade(kGoldDim, alpha));
        renderer_->overlay_triangle(bx, by, rx, ry, tx, ty, fade(render::Rgba{78, 58, 32, 255}, alpha));
    }
    // Small stars at the ends of the long points.
    for (const float sy : {cy - r * 1.22f, cy + r * 1.22f}) {
        const float q = 7 * s;
        renderer_->overlay_triangle(cx - q, sy, cx, sy - q * 0.4f, cx + q, sy, gold);
        renderer_->overlay_triangle(cx - q, sy, cx, sy + q * 0.4f, cx + q, sy, gold);
    }
    renderer_->flush_overlay();  // the name stands over the rose
    const render::FontAtlas* font = logo_font_ && logo_font_->loaded() ? logo_font_.get() : map_font_.get();
    if (!font || !font->loaded()) return;
    const std::string name = "AETERNUM";
    const float size = l.logo_text_size, tracking = 2.0f * s;
    const float tw = font->measure(name, size, tracking);
    const float baseline = cy + size * 0.33f;
    // Engraved look: a dark shadow, a deep gold body, a light top edge.
    renderer_->overlay_font_text(*font, name, cx - tw * 0.5f + 3 * s, baseline + 4 * s, size, tracking, fade(render::Rgba{0, 0, 0, 200}, alpha));
    renderer_->overlay_font_text(*font, name, cx - tw * 0.5f, baseline - 1.2f * s, size, tracking, fade(kGoldBright, alpha));
    renderer_->overlay_font_text(*font, name, cx - tw * 0.5f, baseline, size, tracking, fade(render::Rgba{186, 142, 70, 255}, alpha),
                                 fade(render::Rgba{40, 26, 12, 220}, alpha));
}

// Icons drawn from shapes in the gold of the frame: no emoji, no modern pictograms.
void Application::draw_menu_icon(game::MenuIcon icon, float cx, float cy, float size, render::Rgba c) {
    const float u = size / 2.0f, pi = std::numbers::pi_v<float>;
    const render::Rgba dark = render::Rgba{14, 11, 9, c.a};
    auto disc = [&](float x, float y, float r, render::Rgba col) {
        constexpr int n = 20;
        for (int i = 0; i < n; ++i) {
            const float a0 = static_cast<float>(i) / n * 2 * pi, a1 = static_cast<float>(i + 1) / n * 2 * pi;
            renderer_->overlay_triangle(x, y, x + r * std::cos(a0), y + r * std::sin(a0), x + r * std::cos(a1), y + r * std::sin(a1), col);
        }
    };
    auto line = [&](float x0, float y0, float x1, float y1, float wdt) { renderer_->overlay_line(x0, y0, x1, y1, wdt * u, c); };
    switch (icon) {
        case game::MenuIcon::Fleur: {  // fleur-de-lis
            renderer_->overlay_triangle(cx, cy - u, cx - 0.22f * u, cy - 0.15f * u, cx + 0.22f * u, cy - 0.15f * u, c);
            renderer_->overlay_triangle(cx - 0.22f * u, cy - 0.15f * u, cx + 0.22f * u, cy - 0.15f * u, cx, cy + 0.3f * u, c);
            for (const float side : {-1.0f, 1.0f}) {
                renderer_->overlay_triangle(cx + side * 0.18f * u, cy + 0.05f * u, cx + side * 0.95f * u, cy - 0.55f * u,
                                            cx + side * 0.62f * u, cy + 0.2f * u, c);
                renderer_->overlay_triangle(cx + side * 0.95f * u, cy - 0.55f * u, cx + side * 0.62f * u, cy + 0.2f * u,
                                            cx + side * 0.82f * u, cy + 0.05f * u, c);
                renderer_->overlay_triangle(cx + side * 0.1f * u, cy + 0.42f * u, cx + side * 0.6f * u, cy + 0.95f * u,
                                            cx + side * 0.05f * u, cy + 0.75f * u, c);
            }
            renderer_->overlay_rect(cx - 0.55f * u, cy + 0.22f * u, 1.1f * u, 0.18f * u, c);
            break;
        }
        case game::MenuIcon::Books: {  // books on a shelf
            const float xs[3] = {-0.8f, -0.25f, 0.28f}, ws[3] = {0.42f, 0.42f, 0.46f}, hs[3] = {1.5f, 1.75f, 1.35f};
            for (int i = 0; i < 3; ++i) {
                const float x = cx + xs[i] * u, top = cy + u * 0.85f - hs[i] * u;
                renderer_->overlay_rect(x, top, ws[i] * u, hs[i] * u, c);
                renderer_->overlay_rect(x + 0.06f * u, top + 0.25f * u, (ws[i] - 0.12f) * u, 0.08f * u, dark);
                renderer_->overlay_rect(x + 0.06f * u, top + hs[i] * u - 0.35f * u, (ws[i] - 0.12f) * u, 0.08f * u, dark);
            }
            renderer_->overlay_rect(cx - 0.95f * u, cy + 0.85f * u, 1.9f * u, 0.12f * u, c);
            break;
        }
        case game::MenuIcon::Swords: {  // two crossed swords
            for (const float side : {-1.0f, 1.0f}) {
                line(cx - side * 0.85f * u, cy + 0.85f * u, cx + side * 0.82f * u, cy - 0.82f * u, 0.17f);
                const float gx = cx - side * 0.5f * u, gy = cy + 0.5f * u;  // guard
                line(gx - 0.3f * u, gy - side * 0.3f * u, gx + 0.3f * u, gy + side * 0.3f * u, 0.14f);  // guard, across the blade
                disc(cx - side * 0.9f * u, cy + 0.9f * u, 0.12f * u, c);
            }
            break;
        }
        case game::MenuIcon::Gear: {  // gear
            for (int k = 0; k < 8; ++k) {
                const float ang = static_cast<float>(k) * pi / 4;
                line(cx + 0.55f * u * std::cos(ang), cy + 0.55f * u * std::sin(ang), cx + 0.95f * u * std::cos(ang),
                     cy + 0.95f * u * std::sin(ang), 0.3f);
            }
            disc(cx, cy, 0.7f * u, c);
            disc(cx, cy, 0.3f * u, dark);
            break;
        }
        case game::MenuIcon::OpenBook: {  // open book
            for (const float side : {-1.0f, 1.0f}) {
                renderer_->overlay_triangle(cx, cy - 0.55f * u, cx + side * 0.95f * u, cy - 0.75f * u, cx + side * 0.95f * u, cy + 0.6f * u, c);
                renderer_->overlay_triangle(cx, cy - 0.55f * u, cx, cy + 0.8f * u, cx + side * 0.95f * u, cy + 0.6f * u, c);
                for (int k = 0; k < 3; ++k) {
                    const float y = cy - 0.3f * u + static_cast<float>(k) * 0.3f * u;
                    renderer_->overlay_line(cx + side * 0.2f * u, y, cx + side * 0.75f * u, y - 0.08f * u, 0.07f * u, dark);
                }
            }
            break;
        }
        case game::MenuIcon::Puzzle: {  // puzzle piece
            renderer_->overlay_rect(cx - 0.75f * u, cy - 0.55f * u, 1.3f * u, 1.3f * u, c);
            disc(cx - 0.1f * u, cy - 0.68f * u, 0.27f * u, c);
            disc(cx + 0.68f * u, cy + 0.1f * u, 0.27f * u, c);
            disc(cx - 0.75f * u, cy + 0.1f * u, 0.2f * u, dark);
            break;
        }
        case game::MenuIcon::Laurel: {  // laurel wreath
            for (const float side : {-1.0f, 1.0f}) {
                for (int k = 0; k < 6; ++k) {
                    const float ang = pi / 2 + side * (0.35f + static_cast<float>(k) * 0.42f);
                    const float px = cx + 0.7f * u * std::cos(ang), py = cy + 0.7f * u * std::sin(ang);
                    const float tx = -std::sin(ang) * side, ty = std::cos(ang) * side;  // along the branch
                    const float lx = px + (tx * 0.1f - std::cos(ang) * 0.32f) * u, ly = py + (ty * 0.1f - std::sin(ang) * 0.32f) * u;
                    renderer_->overlay_triangle(px - tx * 0.12f * u, py - ty * 0.12f * u, px + tx * 0.22f * u, py + ty * 0.22f * u, lx, ly, c);
                }
                for (int k = 0; k < 6; ++k) {
                    const float a0 = pi / 2 + side * (0.25f + static_cast<float>(k) * 0.42f), a1 = a0 + side * 0.42f;
                    line(cx + 0.7f * u * std::cos(a0), cy + 0.7f * u * std::sin(a0), cx + 0.7f * u * std::cos(a1), cy + 0.7f * u * std::sin(a1), 0.07f);
                }
            }
            break;
        }
        case game::MenuIcon::Door: {  // arched door
            renderer_->overlay_rect(cx - 0.55f * u, cy - 0.35f * u, 1.1f * u, 1.25f * u, c);
            for (int i = 0; i < 12; ++i) {
                const float a0 = pi + static_cast<float>(i) / 12 * pi, a1 = pi + static_cast<float>(i + 1) / 12 * pi;
                renderer_->overlay_triangle(cx, cy - 0.35f * u, cx + 0.55f * u * std::cos(a0), cy - 0.35f * u + 0.55f * u * std::sin(a0),
                                            cx + 0.55f * u * std::cos(a1), cy - 0.35f * u + 0.55f * u * std::sin(a1), c);
            }
            renderer_->overlay_rect(cx - 0.04f * u, cy - 0.75f * u, 0.08f * u, 1.6f * u, dark);
            disc(cx + 0.28f * u, cy + 0.25f * u, 0.08f * u, dark);
            break;
        }
    }
}

namespace {

// Lines of `text` that fit `width` at `size`.
template <typename Measure>
std::vector<std::string> wrap_text(const std::string& text, float width, float size, Measure measure) {
    std::vector<std::string> lines;
    std::string current;
    std::istringstream words(text);
    for (std::string word; words >> word;) {
        const std::string candidate = current.empty() ? word : current + " " + word;
        if (!current.empty() && measure(candidate, size) > width) {
            lines.push_back(current);
            current = word;
        } else {
            current = candidate;
        }
    }
    if (!current.empty()) lines.push_back(current);
    return lines;
}

}  // namespace

void Application::draw_menu_page(const game::MainMenuLayout& l, float alpha) {
    const float s = l.scale;
    game::ScreenBox b = l.page;
    const float dx = (1.0f - alpha) * 26 * s;  // slides in while it fades in
    b.x0 += dx;
    b.x1 += dx;
    const float bw = b.x1 - b.x0, bh = b.y1 - b.y0;
    renderer_->overlay_rect(b.x0, b.y0, bw, bh, fade(kPanel, alpha));
    for (const auto& [inset, col, t] : {std::tuple{0.0f, kGold, 1.5f}, std::tuple{6.0f * s, kGoldDim, 0.8f}}) {
        const render::Rgba c = fade(col, alpha);
        const float tt = t * s;
        renderer_->overlay_rect(b.x0 + inset, b.y0 + inset, bw - 2 * inset, tt, c);
        renderer_->overlay_rect(b.x0 + inset, b.y1 - inset - tt, bw - 2 * inset, tt, c);
        renderer_->overlay_rect(b.x0 + inset, b.y0 + inset, tt, bh - 2 * inset, c);
        renderer_->overlay_rect(b.x1 - inset - tt, b.y0 + inset, tt, bh - 2 * inset, c);
    }
    const float pad = 38 * s;
    ui_text(std::string(game::screen_title(menu_.screen)), b.x0 + pad, b.y0 + pad + 26 * s, 34 * s, fade(kGoldBright, alpha), true);
    renderer_->overlay_rect(b.x0 + pad, b.y0 + pad + 44 * s, bw - 2 * pad, 1.0f * s, fade(kGoldDim, alpha));
    const game::ScreenBox content{b.x0 + pad, b.y0 + pad + 70 * s, b.x1 - pad, b.y1 - pad - 54 * s};
    // Back to the menu: a real button, also Esc.
    const game::ScreenBox back{b.x0 + pad, b.y1 - pad - 38 * s, b.x0 + pad + 190 * s, b.y1 - pad};
    renderer_->overlay_rect(back.x0, back.y0, back.x1 - back.x0, back.y1 - back.y0, fade(kButton, alpha));
    renderer_->overlay_rect(back.x0, back.y0, back.x1 - back.x0, 1.0f * s, fade(kGoldDim, alpha));
    renderer_->overlay_rect(back.x0, back.y1 - s, back.x1 - back.x0, 1.0f * s, fade(kGoldDim, alpha));
    ui_text("Indietro  (Esc)", back.x0 + 18 * s, back.y1 - 12 * s, 18 * s, fade(kText, alpha));
    menu_hits_.push_back({back, [this] { menu_.back(); }});

    switch (menu_.screen) {
        case game::MenuScreen::NewGame: break;  // the start screen (start_ui.cpp), never a page
        case game::MenuScreen::Options: draw_page_options(content, alpha); break;
        case game::MenuScreen::Encyclopedia: draw_page_encyclopedia(content, alpha); break;
        case game::MenuScreen::Credits: draw_page_credits(content, alpha); break;
        case game::MenuScreen::LoadGame: draw_page_load(content, alpha); break;
        case game::MenuScreen::Multiplayer:
            draw_page_text(content,
                           {"Non disponibile: in sviluppo.",
                            "AETERNUM non ha ancora una parte di rete. Non esistono server, partite pubbliche o connessioni dirette: "
                            "questa pagina non tenta alcun collegamento.",
                            "Il multigiocatore richiede prima regole di gioco deterministiche e il salvataggio delle partite."},
                           alpha);
            break;
        case game::MenuScreen::Mods:
            draw_page_text(content,
                           {"Nessun sistema di mod: in sviluppo.",
                            "Il gioco legge i propri dati da data/ (campagne, dataset storico, province, araldica) ma non carica ancora "
                            "pacchetti esterni, quindi non ci sono mod da elencare o attivare.",
                            "I formati dei dati sono documentati in docs/: saranno la base del futuro supporto alle mod."},
                           alpha);
            break;
        default: break;
    }
}

void Application::draw_page_load(const game::ScreenBox& box, float alpha) {
    const float s = page_scale(camera_->viewport_width(), camera_->viewport_height());
    if (saves_.empty()) {
        draw_page_text(box,
                       {"Nessun salvataggio.", "Salva una partita con F5 dalla mappa, o attiva il salvataggio automatico nelle Opzioni.",
                        "Cartella dei salvataggi: " + saves_dir_.generic_string()},
                       alpha);
        return;
    }
    const float row_h = 70 * s;
    const int visible = std::max(1, static_cast<int>((box.y1 - box.y0 - 30 * s) / row_h));
    page_row_ = std::clamp(page_row_, 0, static_cast<int>(saves_.size()) - 1);
    if (page_row_ < static_cast<int>(page_scroll_)) page_scroll_ = static_cast<float>(page_row_);
    if (page_row_ >= static_cast<int>(page_scroll_) + visible) page_scroll_ = static_cast<float>(page_row_ - visible + 1);
    const int first = static_cast<int>(page_scroll_);
    for (int k = 0; k < visible && first + k < static_cast<int>(saves_.size()); ++k) {
        const int idx = first + k;
        const sim::SaveInfo& info = saves_[static_cast<std::size_t>(idx)];
        const float y = box.y0 + static_cast<float>(k) * row_h;
        const game::ScreenBox row{box.x0, y, box.x1, y + row_h - 8 * s};
        const bool on = idx == page_row_;
        renderer_->overlay_rect(row.x0, row.y0, row.x1 - row.x0, row.y1 - row.y0, fade(on ? kNavy : kButton, alpha));
        if (on) renderer_->overlay_rect(row.x0, row.y0, 3 * s, row.y1 - row.y0, fade(kGoldBright, alpha));
        const sim::SaveMeta& m = info.meta;
        const std::string who = m.player_name.empty() ? std::string("Osservatore") : m.player_name;
        std::string when = m.game_date;
        if (const auto d = sim::parse_date(m.game_date)) when = sim::format_it(*d);
        const std::string title = info.loadable ? who + " · " + when : info.path.filename().string();
        ui_text(title, row.x0 + 18 * s, row.y0 + 27 * s, 20 * s, fade(info.loadable ? (on ? kGoldBright : kText) : kWarn, alpha));
        const std::string detail = info.loadable ? info.path.filename().string() + " · " + m.label + " · scenario " + m.scenario + " · salvato " +
                                                       m.saved_at.substr(0, 16) + " UTC · AETERNUM " + m.game_version
                                                 : "non caricabile: " + info.problem;
        ui_text(detail, row.x0 + 18 * s, row.y0 + 51 * s, 14 * s, fade(info.loadable ? kTextDim : kWarn, alpha));
        if (info.loadable)
            menu_hits_.push_back({row, [this, idx] {
                                      page_row_ = idx;
                                      if (std::string error; !load_game(saves_[static_cast<std::size_t>(idx)].path, error)) menu_notice_ = "Caricamento non riuscito: " + error;
                                  }});
    }
    if (!menu_notice_.empty()) ui_text(menu_notice_, box.x0, box.y1 + 24 * s, 16 * s, fade(kWarn, alpha));
}

void Application::draw_page_text(const game::ScreenBox& box, const std::vector<std::string>& paragraphs, float alpha) {
    const float s = page_scale(camera_->viewport_width(), camera_->viewport_height());
    float y = box.y0;
    const auto measure = [this](const std::string& t, float size) { return ui_width(t, size); };
    for (std::size_t i = 0; i < paragraphs.size(); ++i) {
        const float size = (i == 0 ? 24.0f : 19.0f) * s;
        const render::Rgba color = fade(i == 0 ? kGoldBright : kText, alpha);
        for (const std::string& line : wrap_text(paragraphs[i], std::min(box.x1 - box.x0, 760 * s), size, measure)) {
            y += size * 1.45f;
            if (y > box.y1) return;
            ui_text(line, box.x0, y, size, color);
        }
        y += 14 * s;
    }
}

void Application::select_scenario(int index) {
    if (scenarios_.empty()) return;
    scenario_index_ = std::clamp(index, 0, static_cast<int>(scenarios_.size()) - 1);
    const std::string& id = scenarios_[static_cast<std::size_t>(scenario_index_)].id;
    scenario_preview_.reset();
    if (id != options_.campaign || !campaign_) {  // only to list its states; loading happens on "Inizia"
        geo::IssueLog log;
        scenario_preview_ = world::load_campaign(options_.root / "data/campaigns" / id / "campaign.json", log);
    }
    chosen_tag_.clear();
    page_row_ = 0;
    page_scroll_ = 0;
}

bool Application::start_campaign() {
    if (scenarios_.empty()) {
        menu_notice_ = "Nessuno scenario disponibile.";
        return false;
    }
    const std::string id = scenarios_[static_cast<std::size_t>(scenario_index_)].id;
    // Always a fresh simulation from the scenario file: the same loader as at
    // start, validation against the world map included.
    if (std::string error; !load_campaign_data(id, error)) {
        menu_notice_ = "Scenario non caricato: " + error;
        return false;
    }
    scenario_preview_.reset();
    has_selection_ = false;
    close_state_card();
    apply_mode(render::MapMode::Political);  // rebuilds holders, borders, labels and colours for this campaign
    sim_->state().player = campaign_->nation(chosen_tag_) ? chosen_tag_ : std::string{};
    const std::string& player = sim_->state().player;
    scene_ = Scene::Map;
    game_started_ = true;
    menu_.screen = game::MenuScreen::Main;
    camera_->fit_world();
    camera_->set_center(geo::Vec2{10.0, 25.0});
    if (const world::Nation* n = campaign_->nation(player)) {
        for (const world::ProvinceRecord& p : world_->provinces) {
            if (p.id != n->capital) continue;
            camera_->set_pixels_per_unit(36.0 * pixel_scale_);
            camera_->set_center(projection_->forward(p.label_point));  // the panel stays closed: the map first
            break;
        }
    }
    std::cout << "campaign started: " << id << (player.empty() ? std::string(" (observer)") : " as " + player) << "\n";
    return true;
}

std::vector<std::string> Application::option_values(int row) const {
    auto on_off = [](bool v) { return std::string(v ? "Attivo" : "Disattivo"); };
    switch (row) {
        case 0: return {"Modalità schermo", fullscreen_ ? "Schermo intero" : "Finestra", ""};
        case 1: {
            const auto [w, h] = kWindowSizes[static_cast<std::size_t>(window_size_index_)];
            return {"Risoluzione della finestra", std::to_string(w) + " × " + std::to_string(h),
                    fullscreen_ ? "non usata a schermo intero (risoluzione del desktop)" : ""};
        }
        case 2: return {"Sincronizzazione verticale", on_off(vsync_), ""};
        case 3: return {"Nomi degli Stati sulla mappa", on_off(options_.state_labels), ""};
        case 4: return {"Stemmi sulla mappa (tasto C)", on_off(show_emblems_), ""};
        case 5: return {"Fiumi (tasto R)", on_off(show_rivers_), ""};
        case 6: return {"Salvataggio automatico", kAutosaveNames[autosave_index_], "file autosave.json"};
        case 7: return {"Animazioni dell'interfaccia", on_off(animations_), "scorrimento del pannello della nazione"};
        case kVolumeRow: return {"Volume", "non disponibile", "il gioco non ha ancora audio"};
        default: return {"", "", ""};
    }
}

void Application::apply_option(int row, int delta) {
    if (delta == 0) delta = 1;
    switch (row) {
        case 0:
            if (SDL_SetWindowFullscreen(window_, !fullscreen_)) fullscreen_ = !fullscreen_;
            else menu_notice_ = std::string("Schermo intero non disponibile: ") + SDL_GetError();
            break;
        case 1: {
            if (fullscreen_) break;
            const int n = static_cast<int>(kWindowSizes.size());
            window_size_index_ = ((window_size_index_ + delta) % n + n) % n;
            const auto [w, h] = kWindowSizes[static_cast<std::size_t>(window_size_index_)];
            SDL_SetWindowSize(window_, w, h);
            SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
            break;
        }
        case 2:
            if (SDL_GL_SetSwapInterval(vsync_ ? 0 : 1)) vsync_ = !vsync_;
            break;
        case 3: options_.state_labels = !options_.state_labels; break;
        case 4: show_emblems_ = !show_emblems_; break;
        case 5: show_rivers_ = !show_rivers_; break;
        case 6: autosave_index_ = ((autosave_index_ + delta) % 4 + 4) % 4; break;
        case 7: animations_ = !animations_; break;
        default: break;  // volume: no audio system
    }
}

void Application::draw_page_options(const game::ScreenBox& box, float alpha) {
    const float s = page_scale(camera_->viewport_width(), camera_->viewport_height());
    const float row_h = 54 * s, value_x = box.x0 + (box.x1 - box.x0) * 0.48f;
    for (int r = 0; r < kOptionRows; ++r) {
        const auto v = option_values(r);
        const float y = box.y0 + static_cast<float>(r) * row_h;
        const bool on = r == page_row_, disabled = r == kVolumeRow || (r == 1 && fullscreen_);
        if (on) renderer_->overlay_rect(box.x0 - 12 * s, y, box.x1 - box.x0 + 12 * s, row_h - 6 * s, fade(kNavy, alpha));
        ui_text(v[0], box.x0, y + 31 * s, 19 * s, fade(disabled ? kTextDim : kText, alpha));
        if (r != kVolumeRow) {
            const game::ScreenBox minus{value_x, y + 6 * s, value_x + 34 * s, y + row_h - 12 * s};
            const game::ScreenBox plus{value_x + 300 * s, y + 6 * s, value_x + 334 * s, y + row_h - 12 * s};
            for (const auto& [b, d] : {std::pair{minus, -1}, std::pair{plus, 1}}) {
                // Arrow heads drawn as shapes: the period font has no angle quotes.
                const float ax = (b.x0 + b.x1) * 0.5f, ay = (b.y0 + b.y1) * 0.5f, q = 7 * s;
                const render::Rgba c = fade(disabled ? kGoldDim : kGold, alpha);
                renderer_->overlay_triangle(ax - static_cast<float>(d) * q, ay, ax + static_cast<float>(d) * q * 0.6f, ay - q,
                                            ax + static_cast<float>(d) * q * 0.6f, ay + q, c);
                if (!disabled) menu_hits_.push_back({b, [this, r, d = d] { page_row_ = r; apply_option(r, d); }});
            }
            const float vw = ui_width(v[1], 19 * s);
            ui_text(v[1], value_x + 167 * s - vw * 0.5f, y + 31 * s, 19 * s, fade(disabled ? kTextDim : kGoldBright, alpha));
        } else {
            ui_text(v[1], value_x + 40 * s, y + 31 * s, 19 * s, fade(kTextDim, alpha));
        }
        if (!v[2].empty()) ui_text(v[2], value_x + 350 * s, y + 31 * s, 14 * s, fade(kTextDim, alpha));
    }
    float y = box.y0 + kOptionRows * row_h + 24 * s;
    ui_text("Frecce su/giù: scegli · sinistra/destra o clic sulle frecce: cambia. Le impostazioni valgono per questa sessione:",
            box.x0, y, 15 * s, fade(kTextDim, alpha));
    ui_text("non vengono ancora salvate su disco.", box.x0, y + 21 * s, 15 * s, fade(kTextDim, alpha));
    if (!menu_notice_.empty()) ui_text(menu_notice_, box.x0, y + 50 * s, 16 * s, fade(kWarn, alpha));
}

void Application::draw_page_encyclopedia(const game::ScreenBox& box, float alpha) {
    const float s = page_scale(camera_->viewport_width(), camera_->viewport_height());
    const auto measure = [this](const std::string& t, float size) { return ui_width(t, size); };
    const std::size_t states = campaign_ ? campaign_->nations.size() : 0;
    const std::string tabs[3] = {"Stati (" + std::to_string(states) + ")", "Fonti dei dati", "Glossario"};
    float tx = box.x0;
    for (int i = 0; i < 3; ++i) {
        const float tw = ui_width(tabs[i], 19 * s);
        const bool on = i == encyclopedia_tab_;
        ui_text(tabs[i], tx, box.y0 + 14 * s, 19 * s, fade(on ? kGoldBright : kTextDim, alpha));
        if (on) renderer_->overlay_rect(tx, box.y0 + 22 * s, tw, 2 * s, fade(kGold, alpha));
        menu_hits_.push_back({{tx - 6 * s, box.y0 - 8 * s, tx + tw + 6 * s, box.y0 + 26 * s}, [this, i] {
                                  encyclopedia_tab_ = i;
                                  page_scroll_ = 0;
                              }});
        tx += tw + 34 * s;
    }
    const game::ScreenBox body{box.x0, box.y0 + 48 * s, box.x1, box.y1};
    if (encyclopedia_tab_ == 2) {
        draw_page_text(body,
                       {"Glossario: in sviluppo.",
                        "Il progetto non contiene ancora un glossario. Le voci saranno scritte a partire dalle fonti registrate, "
                        "come il resto dei dati storici, e non inventate per riempire la pagina."},
                       alpha);
        return;
    }
    if (encyclopedia_tab_ == 1) {
        if (!registry_) {
            geo::IssueLog log;
            registry_ = sources::load_registry(options_.root / "data/sources/registry.json", log);
        }
        float y = body.y0;
        if (!registry_) return;
        int index = 0;
        for (const sources::Source& src : registry_->sources) {
            if (index++ < static_cast<int>(page_scroll_)) continue;
            if (y + 60 * s > body.y1) break;
            ui_text(src.title, body.x0, y + 20 * s, 18 * s, fade(kText, alpha));
            const std::string usage = src.usage == sources::Usage::InUse ? "in uso" : (src.usage == sources::Usage::Excluded ? "esclusa" : "candidata");
            for (const std::string& line : wrap_text(src.license.name + " · " + usage + " · revisione: " + std::string(sources::to_string(src.review.status)),
                                                     body.x1 - body.x0, 14 * s, measure)) {
                y += 19 * s;
                ui_text(line, body.x0, y + 20 * s, 14 * s, fade(kTextDim, alpha));
            }
            y += 38 * s;
        }
        return;
    }
    // States of the loaded campaign: list on the left, entry on the right.
    if (!campaign_) {
        draw_page_text(body, {"Nessuna campagna caricata.", campaign_warning_}, alpha);
        return;
    }
    std::vector<const world::Nation*> nations;
    for (const world::Nation& n : campaign_->nations) nations.push_back(&n);
    std::sort(nations.begin(), nations.end(), [](const world::Nation* a, const world::Nation* b) { return a->name < b->name; });
    if (encyclopedia_tag_.empty() && !nations.empty()) encyclopedia_tag_ = nations.front()->tag;
    const float list_w = (body.x1 - body.x0) * 0.32f, row_h = 30 * s;
    const int visible = std::max(1, static_cast<int>((body.y1 - body.y0) / row_h));
    page_scroll_ = std::clamp(page_scroll_, 0.0f, static_cast<float>(std::max(0, static_cast<int>(nations.size()) - visible)));
    const int first = static_cast<int>(page_scroll_);
    for (int k = 0; k < visible && first + k < static_cast<int>(nations.size()); ++k) {
        const world::Nation* n = nations[static_cast<std::size_t>(first + k)];
        const float y = body.y0 + static_cast<float>(k) * row_h;
        const game::ScreenBox row{body.x0, y, body.x0 + list_w, y + row_h - 2 * s};
        const bool on = n->tag == encyclopedia_tag_;
        if (on) renderer_->overlay_rect(row.x0, row.y0, row.x1 - row.x0, row.y1 - row.y0, fade(kNavy, alpha));
        std::string name = n->name;
        while (name.size() > 4 && ui_width(name, 16 * s) > list_w - 20 * s) name = name.substr(0, name.size() - 4) + "…";
        ui_text(name, row.x0 + 10 * s, y + row_h * 0.66f, 16 * s, fade(on ? kGoldBright : kText, alpha));
        menu_hits_.push_back({row, [this, tag = n->tag] { encyclopedia_tag_ = tag; }});
    }
    const world::Nation* n = campaign_->nation(encyclopedia_tag_);
    if (!n) return;
    const float x0 = body.x0 + list_w + 30 * s, width = body.x1 - x0;
    const game::CardSymbol sym = game::card_symbol(heraldry_ ? &*heraldry_ : nullptr, n->entity_id);
    float y = body.y0;
    if (const EmblemTexture* t = sym.present ? emblem_texture(sym.file, true) : nullptr) {
        const heraldry::Fit f = heraldry::fit_image(t->width, t->height, 84 * s, 84 * s);
        renderer_->overlay_image(t->texture, x0 + (84 * s - f.width) * 0.5f, y + (84 * s - f.height) * 0.5f, f.width, f.height, alpha);
    }
    const float hx = x0 + 104 * s;
    float hy = y + 6 * s;
    for (const std::string& line : wrap_text(n->name, body.x1 - hx, 28 * s, [this](const std::string& t, float size) { return ui_width(t, size, true); })) {
        hy += 30 * s;
        ui_text(line, hx, hy, 28 * s, fade(kGoldBright, alpha), true);
    }
    ui_text(game::entity_type_label(n->entity_type) + (n->government.empty() ? "" : " · " + n->government), hx, hy + 26 * s, 16 * s,
            fade(kTextDim, alpha));
    ui_text(sym.caption + " · " + sym.status, hx, hy + 48 * s, 14 * s, fade(sym.present ? kTextDim : kWarn, alpha));
    y = std::max(y + 100 * s, hy + 70 * s);
    auto row = [&](const std::string& label, const std::string& value) {
        if (value.empty() || y > body.y1 - 24 * s) return;
        ui_text(label, x0, y + 18 * s, 15 * s, fade(kGold, alpha));
        for (const std::string& line : wrap_text(value, width - 170 * s, 17 * s, measure)) {
            if (y > body.y1 - 24 * s) return;
            ui_text(line, x0 + 170 * s, y + 18 * s, 17 * s, fade(kText, alpha));
            y += 24 * s;
        }
        y += 6 * s;
    };
    auto join = [](const std::vector<std::string>& v) {
        std::string out;
        for (const std::string& x : v) out += (out.empty() ? "" : ", ") + x;
        return out;
    };
    row("Sovrano", n->ruler);
    row("Capitale", n->capital_name);
    row("Esistenza", n->start_date.empty() && n->end_date.empty() ? std::string{} : n->start_date + " – " + n->end_date);
    row("Religione", join(n->religions));
    row("Cultura", join(n->cultures));
    row("Descrizione", n->notes);
    row("Fonti", n->sources.empty() ? std::string{} : n->sources.front());
    row("Verifica", "bozza: nessun dato di questa voce è stato rivisto da una persona");
}

void Application::draw_page_credits(const game::ScreenBox& box, float alpha) {
    const float s = page_scale(camera_->viewport_width(), camera_->viewport_height());
    struct Line {
        std::string text;
        bool heading;
    };
    std::vector<Line> lines;
    lines.push_back({"AETERNUM", true});
    lines.push_back({std::string("Versione ") + kVersion + " · grand strategy storico open source · licenza MIT (file LICENSE).", false});
    lines.push_back({"Collaboratori", true});
    lines.push_back({"Il repository non contiene ancora un elenco dei collaboratori: nessun nome viene mostrato finché non esiste.", false});
    std::string section;
    for (const game::CreditRow& r : credits_) {
        if (r.cells.size() < 3) continue;
        if (r.section != section) {
            section = r.section;
            lines.push_back({section, true});
        }
        lines.push_back({r.cells[0] + " — " + r.cells[1] + " — " + r.cells[2], false});
    }
    if (!registry_) {
        geo::IssueLog log;
        registry_ = sources::load_registry(options_.root / "data/sources/registry.json", log);
    }
    if (registry_) {
        lines.push_back({"Fonti dei dati in uso", true});
        for (const sources::Source& src : registry_->sources)
            if (src.usage == sources::Usage::InUse) lines.push_back({src.title + " — " + src.license.name, false});
    }
    if (heraldry_) {
        std::size_t images = 0;
        for (const auto& [id, rec] : heraldry_->records) images += rec.symbols.size();
        lines.push_back({"Immagini araldiche", true});
        lines.push_back({std::to_string(images) + " immagini da Wikimedia Commons: autore, file d'origine e licenza di ciascuna in "
                                                  "assets/heraldry/ATTRIBUTION.md.",
                         false});
    }
    lines.push_back({"Sfondo del menu", true});
    lines.push_back({menu_background_credit_.empty() ? "nessuno sfondo caricato" : menu_background_credit_, false});

    const auto measure = [this](const std::string& t, float size) { return ui_width(t, size); };
    std::vector<std::pair<std::string, bool>> wrapped;
    for (const Line& l : lines)
        for (const std::string& w : wrap_text(l.text, box.x1 - box.x0, l.heading ? 18 * s : 16 * s, measure)) wrapped.push_back({w, l.heading});
    const float lh = 25 * s;
    const int visible = std::max(1, static_cast<int>((box.y1 - box.y0) / lh));
    page_scroll_ = std::clamp(page_scroll_, 0.0f, static_cast<float>(std::max(0, static_cast<int>(wrapped.size()) - visible)));
    float y = box.y0;
    for (int k = static_cast<int>(page_scroll_); k < static_cast<int>(wrapped.size()) && y + lh <= box.y1 + 1; ++k) {
        const auto& [text, heading] = wrapped[static_cast<std::size_t>(k)];
        if (heading && k != static_cast<int>(page_scroll_)) y += 8 * s;
        y += lh;
        ui_text(text, box.x0, y, heading ? 18 * s : 16 * s, fade(heading ? kGold : kText, alpha), heading);
    }
    if (static_cast<int>(wrapped.size()) > visible)
        ui_text("rotella o frecce per scorrere", box.x1 - ui_width("rotella o frecce per scorrere", 14 * s), box.y1 + 30 * s, 14 * s,
                fade(kTextDim, alpha));
}

void Application::draw_quit_dialog(float alpha) {
    const float w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    const float s = std::max(std::min(w / 1920.0f, h / 1080.0f), 0.6f);
    renderer_->overlay_rect(0, 0, w, h, fade(render::Rgba{0, 0, 0, 130}, alpha));
    const float bw = 560 * s, bh = 230 * s, x0 = (w - bw) * 0.5f, y0 = (h - bh) * 0.5f;
    renderer_->overlay_rect(x0, y0, bw, bh, fade(kPanel, alpha));
    for (const float yy : {y0, y0 + bh - 1.5f * s}) renderer_->overlay_rect(x0, yy, bw, 1.5f * s, fade(kGold, alpha));
    for (const float xx : {x0, x0 + bw - 1.5f * s}) renderer_->overlay_rect(xx, y0, 1.5f * s, bh, fade(kGold, alpha));
    const std::string title(game::screen_title(game::MenuScreen::QuitConfirm));
    ui_text(title, x0 + (bw - ui_width(title, 30 * s, true)) * 0.5f, y0 + 62 * s, 30 * s, fade(kGoldBright, alpha), true);
    const std::string note = game_started_ ? "La partita non viene salvata all'uscita: salvala prima con F5 dalla mappa." : "Nessuna partita in corso.";
    ui_text(note, x0 + (bw - ui_width(note, 15 * s)) * 0.5f, y0 + 98 * s, 15 * s, fade(kTextDim, alpha));
    const float bwid = 200 * s, by = y0 + bh - 74 * s;
    const std::pair<const char*, bool> buttons[] = {{"Esci", true}, {"Annulla", false}};
    for (int i = 0; i < 2; ++i) {
        const float bx = x0 + bw * 0.5f + (i == 0 ? -bwid - 14 * s : 14 * s);
        const game::ScreenBox b{bx, by, bx + bwid, by + 48 * s};
        renderer_->overlay_rect(b.x0, b.y0, bwid, 48 * s, fade(i == 0 ? kNavy : kButton, alpha));
        for (const float yy : {b.y0, b.y1 - 1.2f * s}) renderer_->overlay_rect(b.x0, yy, bwid, 1.2f * s, fade(i == 0 ? kGoldBright : kGoldDim, alpha));
        const float tw = ui_width(buttons[i].first, 21 * s);
        ui_text(buttons[i].first, (b.x0 + b.x1) * 0.5f - tw * 0.5f, b.y1 - 16 * s, 21 * s, fade(kText, alpha));
        if (buttons[i].second) menu_hits_.push_back({b, [this] { menu_.confirm_quit(); }});
        else menu_hits_.push_back({b, [this] { menu_.back(); }});
    }
    ui_text("Invio: esci · Esc: annulla", x0 + (bw - ui_width("Invio: esci · Esc: annulla", 13 * s)) * 0.5f, y0 + bh - 12 * s, 13 * s,
            fade(kTextDim, alpha));
}

// --- events --------------------------------------------------------------------------------

void Application::menu_activate_page_row(int delta) {
    switch (menu_.screen) {
        case game::MenuScreen::NewGame:
            if (delta == 0) start_campaign();
            else select_scenario(scenario_index_ + delta);
            break;
        case game::MenuScreen::Options: apply_option(page_row_, delta); break;
        case game::MenuScreen::LoadGame:
            if (delta == 0 && page_row_ < static_cast<int>(saves_.size()) && saves_[static_cast<std::size_t>(page_row_)].loadable) {
                if (std::string error; !load_game(saves_[static_cast<std::size_t>(page_row_)].path, error)) menu_notice_ = "Caricamento non riuscito: " + error;
            }
            break;
        case game::MenuScreen::Encyclopedia:
            if (delta != 0) {
                encyclopedia_tab_ = std::clamp(encyclopedia_tab_ + delta, 0, 2);
                page_scroll_ = 0;
            }
            break;
        case game::MenuScreen::QuitConfirm:
            if (delta == 0) menu_.confirm_quit();
            break;
        default: break;
    }
}

bool Application::menu_handle(const SDL_Event& event) {
    const float w = static_cast<float>(camera_->viewport_width()), h = static_cast<float>(camera_->viewport_height());
    const game::MainMenuLayout l = game::layout_main_menu(w, h, menu_background_w_, menu_background_h_, links_.size());
    auto open_focused = [this] {
        const game::MenuScreen before = menu_.screen;
        menu_.activate();
        if (menu_.screen == before) return;
        page_row_ = 0;
        page_scroll_ = 0;
        menu_notice_.clear();
        if (menu_.screen == game::MenuScreen::LoadGame) saves_ = sim::list_saves(saves_dir_);
        if (menu_.screen == game::MenuScreen::NewGame) {
            // "Nuova Partita" is the start screen (docs/start-screen.md): scenario,
            // nation on the real map, then "Gioca". The menu stays on its list.
            menu_.screen = game::MenuScreen::Main;
            open_start_screen();
        }
    };
    switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION: {
            const float x = event.motion.x * pixel_scale_, y = event.motion.y * pixel_scale_;
            for (std::size_t i = 0; i < l.buttons.size(); ++i)
                if (inside(l.buttons[i], x, y)) menu_.hover(static_cast<int>(i));
            link_hover_ = -1;
            for (std::size_t i = 0; i < l.links.size(); ++i)
                if (inside(l.links[i], x, y)) link_hover_ = static_cast<int>(i);
            return true;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            if (event.button.button != SDL_BUTTON_LEFT) return true;
            const float x = event.button.x * pixel_scale_, y = event.button.y * pixel_scale_;
            // Hits are those of the last drawn frame; the action may change the page, so copy it first.
            for (const MenuHit& hit : menu_hits_) {
                if (!inside(hit.box, x, y)) continue;
                const auto action = hit.action;
                action();
                return true;
            }
            for (std::size_t i = 0; i < l.buttons.size(); ++i) {
                if (!inside(l.buttons[i], x, y)) continue;
                menu_.hover(static_cast<int>(i));
                open_focused();
                return true;
            }
            for (std::size_t i = 0; i < l.links.size(); ++i)
                if (inside(l.links[i], x, y) && !SDL_OpenURL(links_[i].url.c_str())) std::cerr << "menu: cannot open " << links_[i].url << "\n";
            return true;
        }
        case SDL_EVENT_MOUSE_WHEEL:
            page_scroll_ -= event.wheel.y * 3.0f;
            if (page_scroll_ < 0) page_scroll_ = 0;
            return true;
        case SDL_EVENT_KEY_DOWN: {
            const SDL_Keycode key = event.key.key;
            const bool enter = key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE;
            // A campaign is running: Esc or F10 on the menu go back to it (the same
            // simulation; nothing is restarted).
            if (game_started_ && sim_ && menu_.screen == game::MenuScreen::Main && (key == SDLK_ESCAPE || key == SDLK_F10)) {
                std::cout << "back to the game, " << sim::format_iso(sim_->state().date()) << std::endl;
                scene_ = Scene::Map;
                return true;
            }
            if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE) {
                menu_.back();
                return true;
            }
            if (menu_.screen == game::MenuScreen::Main) {
                if (key == SDLK_UP) menu_.move(-1);
                else if (key == SDLK_DOWN || key == SDLK_TAB) menu_.move(1);
                else if (enter) open_focused();
                return true;
            }
            if (menu_.screen == game::MenuScreen::QuitConfirm) {
                if (enter) menu_.confirm_quit();
                return true;
            }
            // A page is open: arrows and Enter act on it.
            if (key == SDLK_UP || key == SDLK_DOWN) {
                const int d = key == SDLK_UP ? -1 : 1;
                if (menu_.screen == game::MenuScreen::NewGame) {
                    page_row_ = std::max(0, page_row_ + d);
                    const world::Campaign* c = scenario_preview_ ? &*scenario_preview_ : (campaign_ ? &*campaign_ : nullptr);
                    if (c) {
                        std::vector<const world::Nation*> nations;
                        for (const world::Nation& n : c->nations) nations.push_back(&n);
                        std::sort(nations.begin(), nations.end(), [](const world::Nation* a, const world::Nation* b) { return a->name < b->name; });
                        page_row_ = std::min(page_row_, static_cast<int>(nations.size()));
                        chosen_tag_ = page_row_ == 0 ? std::string{} : nations[static_cast<std::size_t>(page_row_ - 1)]->tag;
                    }
                } else if (menu_.screen == game::MenuScreen::Options) {
                    page_row_ = std::clamp(page_row_ + d, 0, kOptionRows - 1);
                } else if (menu_.screen == game::MenuScreen::LoadGame) {
                    page_row_ = std::clamp(page_row_ + d, 0, std::max(0, static_cast<int>(saves_.size()) - 1));
                } else {
                    page_scroll_ = std::max(0.0f, page_scroll_ + static_cast<float>(d));
                }
            } else if (key == SDLK_LEFT || key == SDLK_RIGHT) {
                menu_activate_page_row(key == SDLK_LEFT ? -1 : 1);
            } else if (key == SDLK_PAGEDOWN || key == SDLK_PAGEUP) {
                page_scroll_ = std::max(0.0f, page_scroll_ + (key == SDLK_PAGEUP ? -10.0f : 10.0f));
            } else if (enter) {
                menu_activate_page_row(0);
            }
            return true;
        }
        default: return false;
    }
}

// Editor-script commands for the menu (automation and screenshots, docs/main-menu.md):
//   scene menu|map · menu open NAME · menu focus N · menu activate · menu back · menu quit
//   menu scenario N · menu nation TAG|none · menu start · menu option ROW DELTA · menu tab N
//   menu entry TAG · menu scroll N
bool Application::run_menu_command(const std::string& line, std::string& error) {
    std::istringstream words(line);
    std::string head, verb;
    words >> head;
    if (head == "scene") {
        words >> verb;
        if (verb == "menu") open_menu();
        else if (verb == "map") scene_ = Scene::Map;
        else return error = "scene menu|map", false;
        return true;
    }
    words >> verb;
    // On the start screen the commands of the old "Nuova partita" page act on it.
    if (scene_ == Scene::Start) {
        if (verb == "scenario") {
            int n = 0;
            words >> n;
            start_select_scenario(n);
        } else if (verb == "nation") {
            std::string tag;
            words >> tag;
            if (tag == "none") chosen_tag_.clear();
            else start_select_nation(tag, false);
        } else if (verb == "start") {
            if (!start_play()) return error = "menu start: " + start_notice_, false;
        } else if (verb == "back") {
            close_start_screen();
        } else {
            return error = "on the start screen: menu scenario|nation|start|back (or the 'start' commands)", false;
        }
        return true;
    }
    if (scene_ != Scene::Menu) return error = "'menu' needs 'scene menu' first", false;
    if (verb == "open") {
        std::string name;
        words >> name;
        const game::MenuScreen target = screen_named(name);
        const auto& entries = game::main_menu_entries();
        for (std::size_t i = 0; i < entries.size(); ++i)
            if (entries[i].screen == target) menu_.hover(static_cast<int>(i));
        SDL_Event key{};
        key.type = SDL_EVENT_KEY_DOWN;
        key.key.key = SDLK_RETURN;
        if (menu_.screen != target) {
            menu_.screen = game::MenuScreen::Main;  // back on the list, as Esc would do
            if (target != game::MenuScreen::Main) menu_handle(key);  // the same path as Enter on the entry
        }
    } else if (verb == "focus") {
        int n = 0;
        words >> n;
        menu_.hover(n);
    } else if (verb == "activate") {
        SDL_Event key{};
        key.type = SDL_EVENT_KEY_DOWN;
        key.key.key = SDLK_RETURN;
        menu_handle(key);
    } else if (verb == "back") {
        menu_.back();
    } else if (verb == "quit") {
        menu_.confirm_quit();
        if (!menu_.quit) return error = "menu quit: the quit question is not open", false;
    } else if (verb == "scenario") {
        int n = 0;
        words >> n;
        select_scenario(n);
    } else if (verb == "nation") {
        std::string tag;
        words >> tag;
        chosen_tag_ = tag == "none" ? std::string{} : tag;
    } else if (verb == "start") {
        if (!start_campaign()) return error = "menu start: " + menu_notice_, false;
    } else if (verb == "option") {
        int row = 0, delta = 1;
        words >> row >> delta;
        page_row_ = row;
        apply_option(row, delta);
    } else if (verb == "tab") {
        words >> encyclopedia_tab_;
    } else if (verb == "entry") {
        words >> encyclopedia_tag_;
    } else if (verb == "scroll") {
        words >> page_scroll_;
    } else {
        return error = "unknown menu command: " + verb, false;
    }
    return true;
}

}  // namespace aeternum::app

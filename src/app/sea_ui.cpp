// Sea zones on the map (docs/seas.md): the navigation network of map mode 6,
// the links of the selected zone, the straits (key K) and the legend. Only
// draws what the imported map says; nothing here changes the data.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "app/application.hpp"
#include "game/seas.hpp"

namespace aeternum::app {

namespace {

constexpr render::Rgba kLinkOpen{150, 196, 204, 70};
constexpr render::Rgba kLinkNarrow{188, 210, 200, 120};
constexpr render::Rgba kLinkStrait{214, 178, 96, 200};
constexpr render::Rgba kLinkSelected{246, 232, 196, 235};
constexpr render::Rgba kStraitMark{222, 186, 104, 245};
constexpr render::Rgba kStraitRim{30, 24, 18, 220};
constexpr render::Rgba kStraitText{238, 220, 172, 235};
constexpr render::Rgba kCoastLink{236, 214, 160, 170};
// As the other panels (application.cpp).
constexpr render::Rgba kPanel{20, 24, 26, 205};
constexpr render::Rgba kText{236, 230, 214, 255};
constexpr render::Rgba kTextDim{176, 172, 160, 255};
constexpr float kTextScale = 2.0f;

render::Rgba link_color(const std::string& type) {
    if (type == "strait") return kLinkStrait;
    if (type == "narrow") return kLinkNarrow;
    return kLinkOpen;
}

}  // namespace

// Screen position of `point`, taking the copy of the world nearest to `near`
// (links across the antimeridian are drawn the short way).
geo::Vec2 Application::to_screen_near(geo::LonLat point, geo::LonLat near) const {
    while (point.lon - near.lon > 180) point.lon -= 360;
    while (point.lon - near.lon < -180) point.lon += 360;
    return to_screen(point);
}

void Application::draw_sea_network() {
    if (world_->sea_zones.empty()) return;
    const float ps = pixel_scale_;
    const double world_px = camera_->world_width() * camera_->pixels_per_unit();
    const float w = static_cast<float>(camera_->viewport_width());
    // The copy of a screen x that is on screen (east-west wrap).
    auto on_screen_x = [&](double x) {
        while (x < -w && world_px > 0) x += world_px;
        while (x > 2 * w && world_px > 0) x -= world_px;
        return static_cast<float>(x);
    };
    const bool network = mode_ == render::MapMode::Seas;
    const std::optional<std::uint32_t> selected =
        has_selection_ && selection_.kind == game::PickKind::SeaZone ? selection_.sea_zone : std::nullopt;
    // Every link once: zone point -> passage -> zone point.
    for (std::uint32_t i = 0; i < world_->sea_zones.size(); ++i) {
        const world::SeaZoneRecord& z = world_->sea_zones[i];
        for (const world::SeaLink& l : z.links) {
            const bool mine = selected && (*selected == i || *selected == l.zone);
            if (!network && !mine) continue;
            if (l.zone < i && !mine) continue;
            if (mine && *selected != i) continue;  // the selected zone draws its own links
            const world::SeaZoneRecord& o = world_->sea_zones[l.zone];
            const geo::Vec2 a = to_screen(z.label_point);
            const geo::Vec2 m = to_screen_near(l.at, z.label_point);
            const geo::Vec2 b = to_screen_near(o.label_point, l.at);
            const float shift = on_screen_x(a.x) - static_cast<float>(a.x);
            const render::Rgba c = mine ? kLinkSelected : link_color(l.type);
            const float width = (mine ? 2.2f : (l.type == "strait" ? 1.6f : 1.0f)) * ps;
            renderer_->overlay_line(static_cast<float>(a.x) + shift, static_cast<float>(a.y), static_cast<float>(m.x) + shift,
                                    static_cast<float>(m.y), width, c);
            renderer_->overlay_line(static_cast<float>(m.x) + shift, static_cast<float>(m.y), static_cast<float>(b.x) + shift,
                                    static_cast<float>(b.y), width, c);
            // The passage itself: a small tick.
            const float r = (mine ? 3.0f : 2.0f) * ps;
            renderer_->overlay_rect(static_cast<float>(m.x) + shift - r, static_cast<float>(m.y) - r, 2 * r, 2 * r, c);
        }
    }
    // Zone points.
    if (network) {
        for (const world::SeaZoneRecord& z : world_->sea_zones) {
            const geo::Vec2 p = to_screen(z.label_point);
            const float x = on_screen_x(p.x), y = static_cast<float>(p.y), r = 2.5f * ps;
            renderer_->overlay_rect(x - r, y - r, 2 * r, 2 * r, z.isolated ? render::Rgba{170, 150, 120, 220} : render::Rgba{220, 230, 226, 200});
        }
    }
    // A coastal land province selected: dashed links to the zones along its coast.
    if (has_selection_ && selection_.kind == game::PickKind::Province && selection_.province) {
        const world::ProvinceRecord& p = world_->provinces[*selection_.province];
        const geo::Vec2 a = to_screen(p.label_point);
        const float shift = on_screen_x(a.x) - static_cast<float>(a.x);
        for (const std::uint32_t zi : p.sea_zones) {
            const world::SeaZoneRecord& z = world_->sea_zones[zi];
            const geo::Vec2 b = to_screen_near(z.label_point, p.label_point);
            const float dx = static_cast<float>(b.x - a.x), dy = static_cast<float>(b.y - a.y);
            const float len = std::hypot(dx, dy);
            for (float t = 0; t < len; t += 12.0f * ps) {
                const float t1 = std::min(len, t + 6.0f * ps);
                renderer_->overlay_line(static_cast<float>(a.x) + shift + dx * t / len, static_cast<float>(a.y) + dy * t / len,
                                        static_cast<float>(a.x) + shift + dx * t1 / len, static_cast<float>(a.y) + dy * t1 / len, 1.6f * ps,
                                        kCoastLink);
            }
        }
    }
}

void Application::draw_straits() {
    if (world_->straits.empty() || !(show_straits_ || mode_ == render::MapMode::Seas)) return;
    const float ps = pixel_scale_;
    const double ppd = camera_->pixels_per_unit() / ps;
    const double world_px = camera_->world_width() * camera_->pixels_per_unit();
    const float w = static_cast<float>(camera_->viewport_width());
    for (const world::StraitRecord& s : world_->straits) {
        geo::Vec2 p = to_screen(s.at);
        while (p.x < 0 && world_px > 0) p.x += world_px;
        while (p.x > w && world_px > 0) p.x -= world_px;
        const float x = static_cast<float>(p.x), y = static_cast<float>(p.y);
        // Two facing wedges: a narrow passage between two shores.
        const float r = 5.0f * ps, g = 1.5f * ps;
        renderer_->overlay_triangle(x - r - g, y - r - g, x - r - g, y + r + g, x + g, y, kStraitRim);
        renderer_->overlay_triangle(x + r + g, y - r - g, x + r + g, y + r + g, x - g, y, kStraitRim);
        renderer_->overlay_triangle(x - r, y - r, x - r, y + r, x - 1.0f * ps, y, kStraitMark);
        renderer_->overlay_triangle(x + r, y - r, x + r, y + r, x + 1.0f * ps, y, kStraitMark);
        if (ppd >= 9.0 && ui_font_ && ui_font_->loaded()) {
            const float size = 13.0f * ps;
            renderer_->overlay_font_text(*ui_font_, s.name, x + r + 5.0f * ps, y + size * 0.35f, size, 0.5f * ps, kStraitText,
                                         render::Rgba{20, 30, 34, 170});
        }
    }
}

void Application::draw_sea_legend(float top) {
    const int w = camera_->viewport_width();
    // As small as the help text: the sea map must stay visible.
    const float s = kTextScale * 0.72f * hud_.scale;
    const float pad = 8.0f * hud_.scale;
    const float line = 12.0f * s;
    const float box_w = 18.0f * hud_.scale;
    std::size_t links = 0, straits_links = 0, coastal = 0;
    for (const world::SeaZoneRecord& z : world_->sea_zones) {
        links += z.links.size();
        for (const world::SeaLink& l : z.links) straits_links += l.type == "strait" ? 1u : 0u;
    }
    for (const world::ProvinceRecord& p : world_->provinces) coastal += p.sea_zones.empty() ? 0u : 1u;
    struct Entry {
        render::Rgba color;
        std::string label;
    };
    auto basin = [](const char* name) {
        const game::Rgba c = game::basin_color(name);
        return render::Rgba{c[0], c[1], c[2], 255};
    };
    const std::vector<Entry> entries = {
        {basin("Oceano Atlantico"), "Atlantico"},     {basin("Mediterraneo"), "Mediterraneo e Mar Nero"},
        {basin("Oceano Indiano"), "Indiano"},         {basin("Oceano Pacifico"), "Pacifico"},
        {basin("Oceano Artico"), "Artico"},           {basin("Oceano Australe"), "Australe"},
        {basin("Mari interni"), "Mari interni (isolati)"},
        {kLinkOpen, "passaggio in mare aperto"},     {kLinkNarrow, "passaggio stretto (< 50 km)"},
        {kLinkStrait, "stretto dichiarato"},
    };
    const std::vector<std::string> head = {
        "Zone marittime: " + std::to_string(world_->sea_zones.size()) + ", collegamenti " + std::to_string(links / 2) + " (" +
            std::to_string(straits_links / 2) + " per stretti)",
        "Province costiere: " + std::to_string(coastal) + " di " + std::to_string(world_->provinces.size()) +
            " (costa non significa porto)"};
    float width = render::MapRenderer::measure_text(head, s)[0];
    for (const Entry& e : entries) width = std::max(width, render::MapRenderer::measure_text({e.label}, s)[0] + box_w + pad);
    const float x = static_cast<float>(w) - width - 2 * pad - 12.0f * hud_.scale;
    const float y = top + 2 * pad;
    const float rows = static_cast<float>(head.size() + entries.size());
    renderer_->overlay_rect(x - pad, y - pad, width + 2 * pad, line * rows + 2 * pad, kPanel);
    panel_blockers_.push_back({x - pad, y - pad, x + width + pad, y + line * rows + pad});
    renderer_->overlay_text(x, y, head, s, kText);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const float row = y + line * static_cast<float>(head.size() + i);
        renderer_->overlay_rect(x, row + 2.0f * hud_.scale, box_w, line - 6.0f * hud_.scale, entries[i].color);
        renderer_->overlay_text(x + box_w + pad, row, {entries[i].label}, s, kTextDim);
    }
}

}  // namespace aeternum::app

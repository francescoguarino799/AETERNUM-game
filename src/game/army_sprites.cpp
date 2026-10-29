#include "game/army_sprites.hpp"

#include <algorithm>
#include <cstdio>
#include <map>

namespace aeternum::game {

const std::vector<SpriteCell>& army_sprite_cells() {
    // Row 16 (0-based) of the sheet is the blue variant; columns 1, 3, 4: a
    // foot soldier, a rider, a siege engine (assets/armies/ATTRIBUTION.md).
    static const std::vector<SpriteCell> cells = {{"infantry", 1, 16}, {"cavalry", 3, 16}, {"artillery", 4, 16}};
    return cells;
}

bool is_team_pixel(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    (void)g;
    return static_cast<int>(b) - static_cast<int>(r) >= 60;
}

ArmySprite cut_army_sprite(const heraldry::Image& sheet, int column, int row) {
    ArmySprite s;
    const int x0 = column * kSpriteSize, y0 = row * kSpriteSize;
    if (column < 0 || row < 0 || x0 + kSpriteSize > sheet.width || y0 + kSpriteSize > sheet.height) return s;
    s.width = s.height = kSpriteSize;
    s.base.assign(kSpriteSize * kSpriteSize * 4, 0);
    s.mask.assign(kSpriteSize * kSpriteSize * 4, 0);
    for (int y = 0; y < kSpriteSize; ++y)
        for (int x = 0; x < kSpriteSize; ++x) {
            const std::size_t from = (static_cast<std::size_t>(y0 + y) * static_cast<std::size_t>(sheet.width) + static_cast<std::size_t>(x0 + x)) * 4;
            const std::size_t to = (static_cast<std::size_t>(y) * kSpriteSize + static_cast<std::size_t>(x)) * 4;
            const std::uint8_t r = sheet.rgba[from], g = sheet.rgba[from + 1], b = sheet.rgba[from + 2], a = sheet.rgba[from + 3];
            if (a == 0) continue;
            if (is_team_pixel(r, g, b)) {
                // The brightness of the blue, so the tint keeps light and shade.
                const auto level = static_cast<std::uint8_t>(std::min(255, b + 23));
                s.mask[to] = s.mask[to + 1] = s.mask[to + 2] = level;
                s.mask[to + 3] = a;
                ++s.team_pixels;
            } else {
                s.base[to] = r;
                s.base[to + 1] = g;
                s.base[to + 2] = b;
                s.base[to + 3] = a;
            }
        }
    return s;
}

const ArmyAtlas::Figure* ArmyAtlas::find(const std::string& unit) const {
    for (const Figure& f : figures)
        if (f.unit == unit) return &f;
    return nullptr;
}

ArmyAtlas build_army_atlas(const heraldry::Image& sheet) {
    ArmyAtlas atlas;
    std::vector<ArmySprite> sprites;
    std::vector<std::string> units;
    for (const SpriteCell& c : army_sprite_cells()) {
        ArmySprite s = cut_army_sprite(sheet, c.column, c.row);
        if (s.width == 0) continue;
        sprites.push_back(std::move(s));
        units.push_back(c.unit);
    }
    if (sprites.empty()) return atlas;
    atlas.width = static_cast<int>(sprites.size()) * 2 * kSpriteSize;
    atlas.height = kSpriteSize;
    atlas.rgba.assign(static_cast<std::size_t>(atlas.width * atlas.height) * 4, 0);
    auto blit = [&](const std::vector<std::uint8_t>& from, int column) {
        for (int y = 0; y < kSpriteSize; ++y)
            for (int x = 0; x < kSpriteSize * 4; ++x)
                atlas.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(atlas.width) + static_cast<std::size_t>(column * kSpriteSize)) * 4 +
                           static_cast<std::size_t>(x)] = from[static_cast<std::size_t>(y * kSpriteSize * 4 + x)];
    };
    const auto w = static_cast<float>(atlas.width);
    for (std::size_t i = 0; i < sprites.size(); ++i) {
        const int col = static_cast<int>(i) * 2;
        blit(sprites[i].base, col);
        blit(sprites[i].mask, col + 1);
        ArmyAtlas::Figure f;
        f.unit = units[i];
        f.base = {static_cast<float>(col * kSpriteSize) / w, static_cast<float>((col + 1) * kSpriteSize) / w};
        f.mask = {static_cast<float>((col + 1) * kSpriteSize) / w, static_cast<float>((col + 2) * kSpriteSize) / w};
        atlas.figures.push_back(f);
    }
    return atlas;
}

ArmyFigures army_figures(const sim::Army& army) {
    ArmyFigures f;
    std::map<std::string, int> by_type;
    for (const sim::Regiment& r : army.regiments) {
        f.men += r.men;
        const bool known = std::any_of(army_sprite_cells().begin(), army_sprite_cells().end(), [&](const SpriteCell& c) { return c.unit == r.type; });
        if (known) ++by_type[r.type];
        else ++f.unknown;
    }
    std::vector<std::pair<std::string, int>> kinds(by_type.begin(), by_type.end());
    std::stable_sort(kinds.begin(), kinds.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    for (const auto& [type, n] : kinds) {
        f.units.push_back(type);
        f.counts.push_back(n);
    }
    return f;
}

std::string short_strength(int men) {
    if (men < 1000) return std::to_string(std::max(0, men));
    char buf[32];
    const int tenths = (men + 50) / 100;
    std::snprintf(buf, sizeof buf, "%d,%dk", tenths / 10, tenths % 10);
    return buf;
}

ArmyDetail army_detail(double ppd) {
    ArmyDetail d;
    if (ppd < 9.0) return d;  // continents in view: the compact marker
    d.miniature = true;
    d.scale = ppd >= 40.0 ? 3 : 2;
    return d;
}

}  // namespace aeternum::game

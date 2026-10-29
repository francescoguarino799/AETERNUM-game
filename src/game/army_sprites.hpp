#pragma once
// Army miniatures (docs/military.md): which figures stand for an army and the
// sprites cut from the sheet of assets/armies/toen (CC BY 4.0, see
// assets/armies/ATTRIBUTION.md). Pure logic: the app makes the textures and
// draws them. An army shows what it is made of: a figure per kind of regiment
// it really has, nothing added for looks.

#include <cstdint>
#include <string>
#include <vector>

#include "heraldry/heraldry.hpp"
#include "sim/simulation.hpp"

namespace aeternum::game {

// Cell of the sheet (16 x 16 pixels) for each kind of unit of data/rules/military.json.
struct SpriteCell {
    std::string unit;  // infantry, cavalry, artillery
    int column = 0, row = 0;
};
[[nodiscard]] const std::vector<SpriteCell>& army_sprite_cells();
inline constexpr int kSpriteSize = 16;

// A figure split in two: the drawing, and the mask of its team colour (the blue
// of the sheet) kept as grey levels, to be tinted with the nation's colour.
struct ArmySprite {
    int width = 0, height = 0;
    std::vector<std::uint8_t> base, mask;  // RGBA, rows top to bottom
    int team_pixels = 0;
};
// Empty sprite (width 0) when the cell is outside the sheet.
[[nodiscard]] ArmySprite cut_army_sprite(const heraldry::Image& sheet, int column, int row);
// Team colour of the sheet's blue variant: blue well above red.
[[nodiscard]] bool is_team_pixel(std::uint8_t r, std::uint8_t g, std::uint8_t b);

// Every figure in one image (drawing and mask side by side): one texture, so the
// figures of all the armies on screen are drawn in one batch.
struct ArmyAtlas {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
    struct Part {
        float u0 = 0, u1 = 0;  // horizontal range in the atlas (the full height)
    };
    struct Figure {
        std::string unit;
        Part base, mask;
    };
    std::vector<Figure> figures;
    [[nodiscard]] const Figure* find(const std::string& unit) const;
};
[[nodiscard]] ArmyAtlas build_army_atlas(const heraldry::Image& sheet);

// The figures of an army: one per kind of regiment it has, the most numerous
// first; regiments of an unknown kind are drawn as nothing and counted apart.
struct ArmyFigures {
    std::vector<std::string> units;  // kinds present, by number of regiments
    std::vector<int> counts;         // regiments of each
    int men = 0, unknown = 0;
};
[[nodiscard]] ArmyFigures army_figures(const sim::Army& army);

// "3,0k" for 3000 men, "850" under a thousand.
[[nodiscard]] std::string short_strength(int men);

// Level of detail from the zoom (logical pixels per degree): none under `far`,
// a compact marker up to `near`, miniatures beyond, drawn at `scale` times 16 px.
struct ArmyDetail {
    bool miniature = false;
    int scale = 1;
};
[[nodiscard]] ArmyDetail army_detail(double pixels_per_degree);

}  // namespace aeternum::game

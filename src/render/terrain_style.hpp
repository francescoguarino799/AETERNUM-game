#pragma once
// How much of the Natural Earth terrain each map mode shows (docs/cartography.md).
// No GL here: the table is tested on its own.

namespace aeternum::render {

// Appended modes keep the numbers of the older ones (scripts and logs print them).
enum class MapMode { Physical, Political, Provinces, Review, Diagnostics, Seas, Economy, Religion, Evolution };

[[nodiscard]] constexpr bool thematic(MapMode m) { return m == MapMode::Economy || m == MapMode::Religion || m == MapMode::Evolution; }

struct TerrainStyle {
    float landcover = 0;  // 0..1: mix of the Natural Earth II colours into the land
    float relief = 0;     // 0..1: strength of the shaded relief on land and provinces
    float sea = 0;        // 0..1: ocean basins and the coastal band
    float hatch_alpha = 1;  // engraving of the mountain ranges (Natural Earth regions)
};

// The physical map shows the most terrain; the political map keeps the owners'
// colours and only shades them; thematic maps shade least, so that their
// colours stay readable as data.
[[nodiscard]] constexpr TerrainStyle terrain_style(MapMode m, bool relief_on) {
    TerrainStyle s;
    switch (m) {
        case MapMode::Physical: s = {0.92f, 1.0f, 1.0f, 0.0f}; break;  // the colours and the relief show the ranges: no engraving on top
        case MapMode::Political: s = {0.0f, 0.55f, 0.85f, 0.45f}; break;
        default: s = {0.0f, thematic(m) ? 0.32f : 0.4f, 0.7f, thematic(m) ? 0.0f : 0.45f}; break;
    }
    if (!relief_on) {
        s.relief = 0;
        s.hatch_alpha = 0;
    }
    return s;
}

}  // namespace aeternum::render

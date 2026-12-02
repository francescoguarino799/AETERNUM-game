// Phase 2.4 (World Map & Interaction): the coordinate chain from the window to the globe, the zoom anchored to the
// cursor at the limits and across the date line, picking on the real map, where labels may go, and the trade network
// of the economic map (only what the simulation has).

#include <gtest/gtest.h>

#include <cmath>
#include <optional>

#include "game/cartography.hpp"
#include "game/map_query.hpp"
#include "game/market_map.hpp"
#include "geo/projection.hpp"
#include "map/camera.hpp"
#include "map/line_lod.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

map::Camera camera_at(int w, int h, double ppu, geo::Vec2 centre) {
    map::Camera c(360.0, -90.0, 90.0);
    c.set_viewport(w, h);
    c.set_pixels_per_unit(ppu);
    c.set_center(centre);
    return c;
}

// Longitude difference folded into -180..180.
double wrap(double d) { return d - 360.0 * std::round(d / 360.0); }

const world::WorldMap& world_map() {
    static const std::optional<world::WorldMap> map = [] {
        std::string error;
        auto m = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
        EXPECT_TRUE(m.has_value()) << error;
        return m;
    }();
    return *map;
}

}  // namespace

// ---- coordinates -------------------------------------------------------------------------------------------------

// The same window point is the same place on the globe at any display density: window coordinates × pixel scale give
// the framebuffer pixels the camera works in, and the camera is set for the same view.
TEST(MapView, WindowPointIsTheSamePlaceAtEveryDensity) {
    const auto projection = geo::make_default_projection();
    for (const double ps : {1.0, 1.25, 1.5, 2.0}) {
        const map::Camera c = camera_at(static_cast<int>(1600 * ps), static_cast<int>(900 * ps), 20.0 * ps, {12.0, 45.0});
        for (const auto& [wx, wy] : {std::pair{800.0, 450.0}, std::pair{10.0, 20.0}, std::pair{1590.0, 880.0}, std::pair{333.3, 777.7}}) {
            const geo::LonLat at = projection->inverse(c.screen_to_world({wx * ps, wy * ps}));
            const map::Camera ref = camera_at(1600, 900, 20.0, {12.0, 45.0});
            const geo::LonLat expected = projection->inverse(ref.screen_to_world({wx, wy}));
            EXPECT_NEAR(at.lon, expected.lon, 1e-9) << ps;
            EXPECT_NEAR(at.lat, expected.lat, 1e-9) << ps;
        }
    }
}

// The point under the cursor stays under it, for every cursor position and step, both ways. The one exception is
// documented: zooming out near a pole, the view would show beyond it, and the poles win (the view slides back inside);
// even then the longitude under the cursor is kept.
TEST(MapView, ZoomKeepsThePointUnderTheCursorEverywhere) {
    int pole_limited = 0;
    for (const double factor : {1.2, 1.0 / 1.2, 3.0, 0.5}) {
        for (double sx = 0; sx <= 1600; sx += 200) {
            for (double sy = 0; sy <= 900; sy += 150) {
                map::Camera c = camera_at(1600, 900, 20.0, {12.0, 30.0});
                const geo::Vec2 before = c.screen_to_world({sx, sy});
                c.zoom_at({sx, sy}, factor);
                const geo::Vec2 after = c.screen_to_world({sx, sy});
                EXPECT_NEAR(wrap(after.x - before.x), 0.0, 1e-9) << sx << "," << sy << " ×" << factor;
                const bool at_pole = c.top() >= 90.0 - 1e-9 || c.bottom() <= -90.0 + 1e-9;
                if (at_pole) {
                    ++pole_limited;
                    EXPECT_LT(factor, 1.0) << "zooming in never meets a pole from this view";
                    EXPECT_LE(c.top(), 90.0 + 1e-9);
                    EXPECT_GE(c.bottom(), -90.0 - 1e-9);
                } else {
                    EXPECT_NEAR(after.y, before.y, 1e-9) << sx << "," << sy << " ×" << factor;
                }
            }
        }
    }
    EXPECT_GT(pole_limited, 0) << "the case is exercised";
}

// Across the date line: the centre wraps, the place under the cursor does not move.
TEST(MapView, ZoomAcrossTheDateLine) {
    map::Camera c = camera_at(1600, 900, 8.0, {175.0, 0.0});
    const geo::Vec2 cursor{1500.0, 300.0};  // east of 180°
    const geo::Vec2 before = c.screen_to_world(cursor);
    EXPECT_GT(before.x, 180.0);
    for (int i = 0; i < 6; ++i) c.zoom_at(cursor, 1.3);
    const geo::Vec2 after = c.screen_to_world(cursor);
    EXPECT_NEAR(wrap(after.x - before.x), 0.0, 1e-9);
    EXPECT_NEAR(after.y, before.y, 1e-9);
    EXPECT_LE(std::abs(c.center().x), 180.0) << "the centre stays in one copy of the world";
}

// At the limits nothing jumps: zooming in past the maximum and out past the minimum leaves the view where it is.
TEST(MapView, ZoomLimitsDoNotJump) {
    map::Camera in = camera_at(1600, 900, 1990.0, {12.0, 45.0});
    in.zoom_at({800, 450}, 1.25);
    EXPECT_DOUBLE_EQ(in.pixels_per_unit(), in.max_pixels_per_unit());
    const geo::Vec2 centre = in.center();
    in.zoom_at({100, 100}, 1.25);  // already at the limit: no change at all
    EXPECT_DOUBLE_EQ(in.center().x, centre.x);
    EXPECT_DOUBLE_EQ(in.center().y, centre.y);
    map::Camera out = camera_at(1600, 900, 6.0, {12.0, 0.0});
    for (int i = 0; i < 10; ++i) out.zoom_at({1200, 700}, 0.5);
    EXPECT_DOUBLE_EQ(out.pixels_per_unit(), out.min_pixels_per_unit());
    EXPECT_GE(out.bottom(), -90.0 - 1e-9) << "never beyond the poles";
    EXPECT_LE(out.top(), 90.0 + 1e-9);
}

// ---- levels of detail of the wide borders ------------------------------------------------------------------------

TEST(MapView, BorderLevelsKeepTheEndsAndDropOnlyWhatIsInvisible) {
    // A polyline of 101 points along a gentle wave (amplitude 0.005 units), then a separate segment.
    std::vector<geo::Vec2> pairs;
    for (int i = 0; i < 100; ++i) {
        const auto x0 = static_cast<double>(i) * 0.1, x1 = static_cast<double>(i + 1) * 0.1;
        pairs.push_back({x0, 0.005 * std::sin(x0)});
        pairs.push_back({x1, 0.005 * std::sin(x1)});
    }
    pairs.push_back({50, 50});
    pairs.push_back({51, 51});
    EXPECT_EQ(map::simplify_segments(pairs, 0.0), pairs) << "level 0 keeps everything";
    const auto coarse = map::simplify_segments(pairs, 0.04);
    ASSERT_EQ(coarse.size(), 4u) << "the wave within the tolerance becomes one segment; the other segment stays";
    EXPECT_DOUBLE_EQ(coarse[0].x, 0.0);
    EXPECT_DOUBLE_EQ(coarse[1].x, 10.0) << "the ends of the polyline are kept: borders still meet";
    EXPECT_DOUBLE_EQ(coarse[2].x, 50.0);
    const auto fine = map::simplify_segments(pairs, 0.001);
    EXPECT_GT(fine.size(), coarse.size()) << "a finer tolerance keeps more of the wave";
    for (std::size_t i = 0; i + 1 < fine.size(); i += 2) EXPECT_LT(fine[i].x, fine[i + 1].x) << "segments keep their direction";
    // A sharp corner is never cut, whatever the level.
    const std::vector<geo::Vec2> corner = {{0, 0}, {1, 0}, {1, 0}, {1, 1}};
    EXPECT_EQ(map::simplify_segments(corner, 0.12).size(), 4u);
}

TEST(MapView, BorderLevelErrorStaysUnderHalfAPixel) {
    EXPECT_EQ(map::line_lod_level(2000.0), 0u) << "the closest zoom: every segment";
    for (const double ppu : {2.0, 4.0, 6.0, 12.0, 18.0, 40.0, 100.0, 2000.0}) {
        const std::size_t level = map::line_lod_level(ppu);
        EXPECT_LE(map::kLineLodTolerance[level] * ppu, 0.5) << ppu;
        if (level + 1 < map::kLineLodTolerance.size()) EXPECT_GT(map::kLineLodTolerance[level + 1] * ppu, 0.5) << "the coarsest that qualifies: " << ppu;
    }
}

// ---- picking on the real map ---------------------------------------------------------------------------------------

// The priority lake, province, land, sea zone, sea on the data of the game: what is under the cursor is what is picked.
TEST(MapView, PicksWhatIsUnderTheCursorOnTheRealMap) {
    const game::MapQuery query(world_map());
    const auto garda = query.pick({10.68, 45.62});  // Lago di Garda
    EXPECT_EQ(garda.kind, game::PickKind::Lake);
    const auto venice = query.pick({12.33, 45.44});
    EXPECT_EQ(venice.kind, game::PickKind::Province);
    ASSERT_TRUE(venice.province.has_value());
    EXPECT_EQ(world_map().provinces[*venice.province].id, "venezia");
    const auto tyrrhenian = query.pick({12.0, 40.0});
    EXPECT_TRUE(tyrrhenian.kind == game::PickKind::SeaZone || tyrrhenian.kind == game::PickKind::Sea);
    EXPECT_FALSE(tyrrhenian.province.has_value());
    // The same place on the other side of the date line is the same feature.
    EXPECT_EQ(query.pick({12.33 + 360.0, 45.44}).feature, venice.feature);
}

// ---- labels --------------------------------------------------------------------------------------------------------

TEST(MapView, LabelsStayInsideTheViewAndOffThePanels) {
    const std::vector<game::ScreenBox> panels = {{0, 0, 1600, 52}, {1080, 52, 1600, 900}};  // top bar, national panel
    const std::vector<game::ScreenBox> armies = {{500, 500, 540, 540}};
    EXPECT_TRUE(game::label_fits({400, 300, 600, 330}, 1600, 900, 12, panels, armies, false));
    EXPECT_FALSE(game::label_fits({400, 40, 600, 70}, 1600, 900, 12, panels, armies, false)) << "under the top bar";
    EXPECT_FALSE(game::label_fits({1000, 300, 1200, 330}, 1600, 900, 12, panels, armies, true)) << "under the panel";
    EXPECT_FALSE(game::label_fits({5, 300, 200, 330}, 1600, 900, 12, panels, armies, false)) << "out of the view";
    EXPECT_FALSE(game::label_fits({480, 510, 600, 530}, 1600, 900, 12, panels, armies, false)) << "a small name gives way to an army";
    EXPECT_TRUE(game::label_fits({480, 510, 600, 530}, 1600, 900, 12, panels, armies, true)) << "a state's name never does";
    EXPECT_TRUE(game::label_fits({400, 300, 600, 330}, 1600, 900, 12, {{0, 0, 0, 0}}, {}, false)) << "an empty box blocks nothing";
}

TEST(MapView, LabelPlacementIsDeterministicAndByPriority) {
    const std::vector<game::ScreenBox> boxes = {{100, 100, 300, 130}, {150, 110, 350, 140}, {400, 100, 500, 130}, {120, 105, 250, 125}};
    const std::vector<double> priority = {500, 900, 100, 900};  // two at the same priority: the first one listed wins
    const auto a = game::place_labels(boxes, priority, 6);
    const auto b = game::place_labels(boxes, priority, 6);
    EXPECT_EQ(a, b);
    ASSERT_EQ(a.size(), 2u);
    EXPECT_EQ(a[0], 1u);
    EXPECT_EQ(a[1], 2u);
}

// ---- the trade network of the economic map --------------------------------------------------------------------------

TEST(MapView, MarketsAreThoseOfTheSimulation) {
    sim::GameState s;
    EXPECT_TRUE(game::market_map(s).empty()) << "no trade network: nothing drawn";
    EXPECT_EQ(game::market_rows(s, "venezia").front().value, "nessun mercato in questa partita");
    sim::Market a, b;
    a.id = "mkt_a", a.name = "mercato di A", a.lat_milli = 45'000, a.lon_milli = 12'000, a.provinces = {"venezia", "padova"};
    b.id = "mkt_b", b.name = "mercato di B", b.lat_milli = 41'000, b.lon_milli = 2'000, b.provinces = {"barcellona"};
    s.markets = {{a.id, a}, {b.id, b}};
    sim::TradeLink sea, land, closed, dangling;
    sea.id = "lnk_sea", sea.a = "mkt_a", sea.b = "mkt_b", sea.mode = "sea", sea.used = 4'000'000;
    land.id = "lnk_land", land.a = "mkt_a", land.b = "mkt_b", land.mode = "land", land.used = 0;
    closed.id = "lnk_war", closed.a = "mkt_a", closed.b = "mkt_b", closed.mode = "land", closed.open = false, closed.closed = "war";
    dangling.id = "lnk_x", dangling.a = "mkt_a", dangling.b = "mkt_missing", dangling.mode = "land";
    s.trade_links = {{sea.id, sea}, {land.id, land}, {closed.id, closed}, {dangling.id, dangling}};
    s.province_goods["venezia"].market = "mkt_a";
    const game::MarketMap m = game::market_map(s);
    ASSERT_EQ(m.markets.size(), 2u);
    EXPECT_NEAR(m.markets[0].at.lon, 12.0, 1e-9);
    EXPECT_NEAR(m.markets[0].at.lat, 45.0, 1e-9);
    EXPECT_EQ(m.markets[0].provinces, 2u);
    ASSERT_EQ(m.links.size(), 3u) << "a link to a market that does not exist is not drawn";
    EXPECT_EQ(m.max_used, 4'000'000);
    EXPECT_EQ(m.open, 2u);
    EXPECT_EQ(m.closed, 1u);
    EXPECT_EQ(m.used, 1u);
    EXPECT_FLOAT_EQ(game::link_weight(4'000'000, m.max_used), 1.0f);
    EXPECT_FLOAT_EQ(game::link_weight(1'000'000, m.max_used), 0.5f);
    EXPECT_FLOAT_EQ(game::link_weight(0, m.max_used), 0.0f) << "nothing carried: no weight";
    EXPECT_FLOAT_EQ(game::link_weight(5, 0), 0.0f);
    const auto rows = game::market_rows(s, "venezia");
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].value, "mercato di A");
    EXPECT_EQ(rows[1].value, "3 aperti, 1 chiuso");  // the dangling link counts: it is the simulation's
    EXPECT_NE(rows[1].note.find("4000 t"), std::string::npos);
}

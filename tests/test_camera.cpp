#include <gtest/gtest.h>

#include "map/camera.hpp"
#include "map/lod.hpp"

using namespace aeternum;

namespace {
map::Camera make_camera() {
    map::Camera camera(360.0, -90.0, 90.0);
    camera.set_viewport(1600, 900);
    camera.set_pixels_per_unit(20.0);
    camera.set_center({10.0, 40.0});
    return camera;
}
}  // namespace

TEST(Camera, ScreenWorldRoundTrip) {
    const map::Camera camera = make_camera();
    const geo::Vec2 world = camera.screen_to_world({100.0, 700.0});
    const geo::Vec2 back = camera.world_to_screen(world);
    EXPECT_NEAR(back.x, 100.0, 1e-9);
    EXPECT_NEAR(back.y, 700.0, 1e-9);
    const geo::Vec2 centre = camera.screen_to_world({800.0, 450.0});
    EXPECT_NEAR(centre.x, 10.0, 1e-9);
    EXPECT_NEAR(centre.y, 40.0, 1e-9);
}

TEST(Camera, ScreenYPointsSouth) {
    const map::Camera camera = make_camera();
    EXPECT_GT(camera.screen_to_world({800, 0}).y, camera.screen_to_world({800, 900}).y);
}

TEST(Camera, ZoomKeepsTheCursorPointFixed) {
    map::Camera camera = make_camera();
    const geo::Vec2 cursor{300.0, 200.0};
    const geo::Vec2 before = camera.screen_to_world(cursor);
    camera.zoom_at(cursor, 2.0);
    const geo::Vec2 after = camera.screen_to_world(cursor);
    EXPECT_NEAR(after.x, before.x, 1e-9);
    EXPECT_NEAR(after.y, before.y, 1e-9);
    EXPECT_DOUBLE_EQ(camera.pixels_per_unit(), 40.0);
}

TEST(Camera, PanMovesOppositeToTheDrag) {
    map::Camera camera = make_camera();
    camera.pan_pixels(200.0, 0.0);  // drag right -> view moves west
    EXPECT_NEAR(camera.center().x, 0.0, 1e-9);
    camera.pan_pixels(0.0, 100.0);  // drag down -> view moves north
    EXPECT_NEAR(camera.center().y, 45.0, 1e-9);
}

TEST(Camera, WrapsEastWest) {
    map::Camera camera = make_camera();
    camera.set_center({190.0, 0.0});
    EXPECT_NEAR(camera.center().x, -170.0, 1e-9);
    camera.set_center({-540.0, 0.0});
    EXPECT_NEAR(camera.center().x, -180.0, 1e-9);
}

TEST(Camera, NeverShowsBeyondThePoles) {
    map::Camera camera = make_camera();
    camera.set_center({0.0, 89.0});
    EXPECT_LE(camera.top(), 90.0 + 1e-9);
    camera.set_center({0.0, -89.0});
    EXPECT_GE(camera.bottom(), -90.0 - 1e-9);
}

TEST(Camera, ZoomIsClamped) {
    map::Camera camera = make_camera();
    camera.set_pixels_per_unit(0.01);
    EXPECT_DOUBLE_EQ(camera.pixels_per_unit(), 900.0 / 180.0) << "whole map height at most";
    camera.set_pixels_per_unit(1e9);
    EXPECT_DOUBLE_EQ(camera.pixels_per_unit(), camera.max_pixels_per_unit());
}

TEST(LevelOfDetail, ThresholdsPickNaturalEarthScales) {
    EXPECT_EQ(map::choose_detail(4.0), map::DetailLevel::Coarse110m);
    EXPECT_EQ(map::choose_detail(5.0), map::DetailLevel::Medium50m);
    EXPECT_EQ(map::choose_detail(21.9), map::DetailLevel::Medium50m);
    EXPECT_EQ(map::choose_detail(22.0), map::DetailLevel::Fine10m);
    EXPECT_EQ(map::detail_name(map::DetailLevel::Fine10m), "1:10m");
}

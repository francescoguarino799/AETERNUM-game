#include <gtest/gtest.h>

#include <cmath>

#include "geo/geometry.hpp"
#include "test_support.hpp"

using namespace aeternum;
using aeternum::test::square;
using aeternum::test::square_with_hole;

TEST(Geometry, SignedAreaFollowsOrientation) {
    geo::Polygon p = square(0, 0, 2);
    EXPECT_DOUBLE_EQ(geo::signed_area_deg2(p.outer), 4.0);
    std::reverse(p.outer.begin(), p.outer.end());
    EXPECT_DOUBLE_EQ(geo::signed_area_deg2(p.outer), -4.0);
}

TEST(Geometry, NormalizeOrientationMakesOuterCcwAndHolesCw) {
    geo::Polygon p = square_with_hole(0, 0, 10, 2);
    std::reverse(p.outer.begin(), p.outer.end());
    std::reverse(p.holes[0].begin(), p.holes[0].end());
    geo::normalize_orientation(p);
    EXPECT_GT(geo::signed_area_deg2(p.outer), 0.0);
    EXPECT_LT(geo::signed_area_deg2(p.holes[0]), 0.0);
}

TEST(Geometry, SphericalAreaOfOneDegreeCellAtEquator) {
    // Exact value for a 1x1 degree cell on a sphere of radius R starting at the equator:
    // R^2 * (pi/180) * sin(1 deg)
    const double expected = geo::kEarthRadiusKm * geo::kEarthRadiusKm * (3.141592653589793 / 180.0) *
                            std::sin(3.141592653589793 / 180.0);
    EXPECT_NEAR(geo::polygon_area_km2(square(0, 0, 1)), expected, expected * 1e-9);
}

TEST(Geometry, AreaShrinksTowardThePoles) {
    EXPECT_GT(geo::polygon_area_km2(square(0, 0, 1)), geo::polygon_area_km2(square(0, 60, 1)) * 1.9);
}

TEST(Geometry, HolesAreSubtracted) {
    EXPECT_DOUBLE_EQ(geo::polygon_area_deg2(square_with_hole(0, 0, 10, 2)), 96.0);
}

TEST(Geometry, PointInPolygonRespectsHoles) {
    const geo::Polygon p = square_with_hole(0, 0, 10, 2);
    EXPECT_TRUE(geo::point_in_polygon({1, 1}, p));
    EXPECT_FALSE(geo::point_in_polygon({5, 5}, p)) << "inside the hole";
    EXPECT_FALSE(geo::point_in_polygon({11, 5}, p));
}

TEST(Geometry, InteriorPointIsInsideConcaveShapes) {
    // U shape: the bounding-box centre is outside.
    geo::Polygon u;
    u.outer = {{0, 0}, {10, 0}, {10, 10}, {7, 10}, {7, 3}, {3, 3}, {3, 10}, {0, 10}};
    EXPECT_FALSE(geo::point_in_polygon({5, 5}, u));
    EXPECT_TRUE(geo::point_in_polygon(geo::interior_point(u), u));
    const geo::Polygon holed = square_with_hole(0, 0, 10, 8);
    EXPECT_TRUE(geo::point_in_polygon(geo::interior_point(holed), holed));
}

TEST(Geometry, BoundsOfMultiPolygon) {
    const geo::Bounds b = geo::bounds_of(geo::MultiPolygon{square(0, 0, 1), square(10, -5, 2)});
    EXPECT_DOUBLE_EQ(b.min_lon, 0);
    EXPECT_DOUBLE_EQ(b.min_lat, -5);
    EXPECT_DOUBLE_EQ(b.max_lon, 12);
    EXPECT_DOUBLE_EQ(b.max_lat, 1);
}

#include <gtest/gtest.h>

#include "geo/antimeridian.hpp"
#include "geo/geometry.hpp"

using namespace aeternum;

namespace {

double total_area(const geo::MultiPolygon& m) {
    double a = 0;
    for (const auto& p : m) a += geo::polygon_area_deg2(p);
    return a;
}

void expect_inside_world(const geo::MultiPolygon& m) {
    for (const auto& p : m) {
        for (const auto& v : p.outer) {
            EXPECT_GE(v.lon, -180.0);
            EXPECT_LE(v.lon, 180.0);
            EXPECT_GE(v.lat, -90.0);
            EXPECT_LE(v.lat, 90.0);
        }
    }
}

}  // namespace

TEST(Antimeridian, OrdinaryPolygonIsUnchanged) {
    geo::Polygon p;
    p.outer = {{10, 10}, {20, 10}, {20, 20}, {10, 20}};
    const auto out = geo::split_polygon_at_antimeridian(p);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].outer, p.outer);
}

TEST(Antimeridian, CrossingPolygonIsSplitInTwo) {
    // 4 x 2 degree box centred on 180, written as GeoJSON would (wrapping coordinates).
    geo::Polygon p;
    p.outer = {{178, -1}, {-178, -1}, {-178, 1}, {178, 1}};
    ASSERT_TRUE(geo::ring_crosses_antimeridian(p.outer));
    const auto out = geo::split_polygon_at_antimeridian(p);
    ASSERT_EQ(out.size(), 2u);
    EXPECT_NEAR(total_area(out), 8.0, 1e-6);
    expect_inside_world(out);
    const geo::Bounds west = geo::bounds_of(out[0]);
    const geo::Bounds east = geo::bounds_of(out[1]);
    EXPECT_TRUE((west.max_lon == 180.0 && east.min_lon == -180.0) || (west.min_lon == -180.0 && east.max_lon == 180.0));
}

TEST(Antimeridian, HoleCrossingTheLineStaysAHole) {
    geo::Polygon p;
    p.outer = {{170, -10}, {-170, -10}, {-170, 10}, {170, 10}};
    p.holes.push_back({{178, -2}, {178, 2}, {-178, 2}, {-178, -2}});
    const auto out = geo::split_polygon_at_antimeridian(p);
    EXPECT_NEAR(total_area(out), 20.0 * 20.0 - 4.0 * 4.0, 1e-6);
    expect_inside_world(out);
}

TEST(Antimeridian, RingAroundTheSouthPoleIsClosedThroughThePole) {
    // An Antarctica-like ring: goes once around the planet at -70.
    geo::Polygon p;
    for (int lon = -180; lon < 180; lon += 30) p.outer.push_back({static_cast<double>(lon) + 10.0, -70.0});
    geo::IssueLog log;
    const auto out = geo::split_polygon_at_antimeridian(p, &log);
    EXPECT_EQ(log.count("antimeridian.polar_ring"), 1u);
    // Cap from -70 to -90 over 360 degrees of longitude.
    EXPECT_NEAR(total_area(out), 360.0 * 20.0, 1e-6);
    expect_inside_world(out);
}

TEST(Antimeridian, NaturalEarthStyleCutEdgeAt180IsHandled) {
    // A western-hemisphere island whose cut edge is written as +180.
    geo::Polygon p;
    p.outer = {{180, 65}, {-175, 65}, {-175, 68}, {180, 68}};
    const auto out = geo::split_polygon_at_antimeridian(p);
    EXPECT_NEAR(total_area(out), 15.0, 1e-6);
    expect_inside_world(out);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_DOUBLE_EQ(geo::bounds_of(out[0]).min_lon, -180.0);
}

TEST(Antimeridian, LineIsCutWithInterpolatedCrossing) {
    const geo::LineString line{{178, 0}, {-178, 2}, {-170, 2}};
    const auto parts = geo::split_line_at_antimeridian(line);
    ASSERT_EQ(parts.size(), 2u);
    EXPECT_DOUBLE_EQ(parts[0].back().lon, 180.0);
    EXPECT_DOUBLE_EQ(parts[1].front().lon, -180.0);
    EXPECT_NEAR(parts[0].back().lat, 1.0, 1e-12);
    EXPECT_EQ(parts[1].back(), (geo::LonLat{-170, 2}));
}

TEST(Antimeridian, LineWithoutCrossingIsUntouched) {
    const geo::LineString line{{10, 0}, {20, 1}};
    const auto parts = geo::split_line_at_antimeridian(line);
    ASSERT_EQ(parts.size(), 1u);
    EXPECT_EQ(parts[0], line);
}

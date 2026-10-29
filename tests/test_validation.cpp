#include <gtest/gtest.h>

#include <limits>

#include "geo/geometry.hpp"
#include "geo/validation.hpp"
#include "test_support.hpp"

using namespace aeternum;

TEST(Validation, ClosingPointAndDuplicatesAreRemoved) {
    geo::Ring ring{{0, 0}, {1, 0}, {1, 0}, {1, 1}, {0, 1}, {0, 0}};
    geo::IssueLog log;
    ASSERT_TRUE(geo::sanitize_ring(ring, "test", log));
    EXPECT_EQ(ring.size(), 4u);
    EXPECT_EQ(log.error_count(), 0u);
}

TEST(Validation, NonFiniteVerticesAreAnError) {
    geo::Ring ring{{0, 0}, {std::numeric_limits<double>::quiet_NaN(), 0}, {1, 0}, {1, 1}, {0, 1}};
    geo::IssueLog log;
    EXPECT_TRUE(geo::sanitize_ring(ring, "test", log));
    EXPECT_EQ(log.count("ring.non_finite"), 1u);
    EXPECT_EQ(ring.size(), 4u);
}

TEST(Validation, OutOfRangeCoordinatesAreReported) {
    geo::Ring ring{{0, 0}, {1, 0}, {1, 95}, {0, 1}};
    geo::IssueLog log;
    geo::sanitize_ring(ring, "test", log);
    EXPECT_EQ(log.count("ring.out_of_range"), 1u);
    EXPECT_DOUBLE_EQ(ring[2].lat, 90.0) << "latitude is clamped";
}

TEST(Validation, DegenerateAndZeroAreaRingsAreDropped) {
    geo::IssueLog log;
    geo::Ring two{{0, 0}, {1, 1}, {0, 0}};
    EXPECT_FALSE(geo::sanitize_ring(two, "a", log));
    geo::Ring flat{{0, 0}, {1, 1}, {2, 2}, {0, 0}};
    EXPECT_FALSE(geo::sanitize_ring(flat, "b", log));
    EXPECT_EQ(log.count("ring.degenerate"), 1u);
    EXPECT_EQ(log.count("ring.zero_area"), 1u);
}

TEST(Validation, BowTieIsRepairedIntoTwoTriangles) {
    geo::Polygon bow;
    bow.outer = {{0, 0}, {2, 2}, {2, 0}, {0, 2}};  // self-intersecting
    geo::IssueLog log;
    const geo::MultiPolygon repaired = geo::repair_polygon(bow, "bow", log);
    EXPECT_EQ(repaired.size(), 2u);
    EXPECT_EQ(log.count("polygon.repaired"), 1u);
    double area = 0;
    for (const auto& p : repaired) area += geo::polygon_area_deg2(p);
    EXPECT_NEAR(area, 2.0, 1e-6);
}

TEST(Validation, ValidPolygonPassesWithoutWarnings) {
    geo::IssueLog log;
    const auto repaired = geo::repair_polygon(test::square_with_hole(5, 5, 10, 2), "ok", log);
    ASSERT_EQ(repaired.size(), 1u);
    EXPECT_EQ(repaired[0].holes.size(), 1u);
    EXPECT_EQ(log.items().size(), 0u);
    EXPECT_NEAR(geo::polygon_area_deg2(repaired[0]), 96.0, 1e-6);
}

TEST(Validation, WrongOrientationIsFixedNotRejected) {
    geo::Polygon cw = test::square(0, 0, 3);
    std::reverse(cw.outer.begin(), cw.outer.end());
    geo::IssueLog log;
    const auto repaired = geo::repair_polygon(cw, "cw", log);
    ASSERT_EQ(repaired.size(), 1u);
    EXPECT_GT(geo::signed_area_deg2(repaired[0].outer), 0.0);
    EXPECT_EQ(log.items().size(), 0u);
}

TEST(Validation, HoleOutsideItsOuterRingIsDetected) {
    geo::Polygon p = test::square(0, 0, 4);
    p.holes.push_back({{10, 10}, {10, 11}, {11, 11}, {11, 10}});  // not inside the outer ring
    geo::IssueLog log;
    (void)geo::repair_polygon(p, "bad hole", log);
    EXPECT_EQ(log.count("polygon.repaired"), 1u);
}

#include <gtest/gtest.h>

#include "geo/projection.hpp"

using namespace aeternum;

TEST(Projection, EquirectangularRoundTrip) {
    const geo::Equirectangular projection;
    for (const geo::LonLat p : {geo::LonLat{0, 0}, {12.33, 45.44}, {-179.9, -89.5}, {180, 90}, {-73.9, 40.7}}) {
        const geo::LonLat back = projection.inverse(projection.forward(p));
        EXPECT_NEAR(back.lon, p.lon, 1e-12);
        EXPECT_NEAR(back.lat, p.lat, 1e-12);
    }
    EXPECT_DOUBLE_EQ(projection.world_width(), 360.0);
    EXPECT_EQ(projection.name(), "equirectangular");
}

TEST(Projection, StandardParallelScalesLongitude) {
    const geo::Equirectangular projection(60.0);
    EXPECT_NEAR(projection.forward({10, 0}).x, 5.0, 1e-12);
    EXPECT_NEAR(projection.world_width(), 180.0, 1e-9);
    EXPECT_NEAR(projection.inverse({5.0, 20.0}).lon, 10.0, 1e-12);
}

TEST(Projection, InverseClampsLatitude) {
    const geo::Equirectangular projection;
    EXPECT_DOUBLE_EQ(projection.inverse({0, 120}).lat, 90.0);
    EXPECT_DOUBLE_EQ(projection.inverse({0, -95}).lat, -90.0);
}

TEST(Projection, WrapLongitude) {
    EXPECT_DOUBLE_EQ(geo::wrap_longitude(190.0), -170.0);
    EXPECT_DOUBLE_EQ(geo::wrap_longitude(-190.0), 170.0);
    EXPECT_DOUBLE_EQ(geo::wrap_longitude(540.0), -180.0);
    EXPECT_DOUBLE_EQ(geo::wrap_longitude(12.5), 12.5);
}

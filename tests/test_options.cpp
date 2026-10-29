#include <gtest/gtest.h>

#include "app/options.hpp"

using namespace aeternum;

TEST(Options, Defaults) {
    app::Options o;
    EXPECT_EQ(app::parse_options({}, o), "");
    EXPECT_EQ(o.campaign, "world_1444");
    EXPECT_EQ(o.width, 1600);
    EXPECT_FALSE(o.view_center.has_value());
}

TEST(Options, ParsesAutomationFlags) {
    app::Options o;
    EXPECT_EQ(app::parse_options({"--view", "12.3,42.3,95", "--select", "12.33,45.44", "--mode", "provinces",
                                  "--size", "800x600", "--screenshot", "out.bmp", "--modern-borders"},
                                 o),
              "");
    ASSERT_TRUE(o.view_center.has_value());
    EXPECT_DOUBLE_EQ(o.view_center->lon, 12.3);
    EXPECT_DOUBLE_EQ(*o.view_pixels_per_degree, 95.0);
    EXPECT_DOUBLE_EQ(o.select->lat, 45.44);
    EXPECT_EQ(o.mode, app::StartMode::Provinces);
    EXPECT_EQ(o.width, 800);
    EXPECT_EQ(o.screenshot, "out.bmp");
    EXPECT_TRUE(o.modern_borders);
}

TEST(Options, RejectsBadValues) {
    app::Options o;
    EXPECT_NE(app::parse_options({"--view", "12,42"}, o), "");
    EXPECT_NE(app::parse_options({"--size", "10x10"}, o), "");
    EXPECT_NE(app::parse_options({"--mode", "dreamy"}, o), "");
    EXPECT_NE(app::parse_options({"--select"}, o), "");
    EXPECT_NE(app::parse_options({"--frames", "0"}, o), "");
    EXPECT_NE(app::parse_options({"--bogus"}, o), "");
}

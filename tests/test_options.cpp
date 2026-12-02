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

// Phase 2.2b: the RmlUi prototype is a developer tool. Phase 2.7: the national panel is drawn only with the components,
// so the --ui-components switch is gone and is refused like any unknown option.
TEST(Options, DeveloperModeAndInterfaceComponents) {
    app::Options o;
    ASSERT_EQ(app::parse_options({}, o), "");
    EXPECT_FALSE(o.developer);
    EXPECT_FALSE(o.rmlui);
    ASSERT_EQ(app::parse_options({"--developer", "--rmlui"}, o), "");
    EXPECT_TRUE(o.developer);
    EXPECT_TRUE(o.rmlui);
    app::Options removed;
    EXPECT_NE(app::parse_options({"--ui-components"}, removed), "");
}

// Phase 2.3: --debug is the developer mode (with the F3 panel open, as before); --developer stays as its alias.
TEST(Options, DebugIsTheDeveloperMode) {
    app::Options plain;
    ASSERT_EQ(app::parse_options({}, plain), "");
    EXPECT_FALSE(plain.developer);
    EXPECT_FALSE(plain.debug_panel);
    app::Options debug;
    ASSERT_EQ(app::parse_options({"--debug"}, debug), "");
    EXPECT_TRUE(debug.developer);
    EXPECT_TRUE(debug.debug_panel);
    app::Options alias;
    ASSERT_EQ(app::parse_options({"--developer"}, alias), "");
    EXPECT_TRUE(alias.developer);
    EXPECT_FALSE(alias.debug_panel) << "the scripts of 2.2b keep their pictures";
}

// Phase 2.3: the preferences file, and what the command line overrides for one run.
TEST(Options, PreferencesAndOverrides) {
    app::Options o;
    ASSERT_EQ(app::parse_options({}, o), "");
    EXPECT_TRUE(o.preferences.empty());
    EXPECT_FALSE(o.no_preferences);
    EXPECT_FALSE(o.size_given || o.vsync_given || o.ui_scale_given || o.state_labels_given || o.emblems_given);
    app::Options p;
    ASSERT_EQ(app::parse_options({"--preferences", "p.json", "--size", "1280x720", "--no-vsync", "--ui-scale", "130", "--no-state-labels",
                                  "--no-emblems"},
                                 p),
              "");
    EXPECT_EQ(p.preferences, "p.json");
    EXPECT_TRUE(p.size_given && p.vsync_given && p.ui_scale_given && p.state_labels_given && p.emblems_given);
    app::Options n;
    ASSERT_EQ(app::parse_options({"--no-preferences"}, n), "");
    EXPECT_TRUE(n.no_preferences);
    EXPECT_NE(app::parse_options({"--preferences"}, n), "");
}

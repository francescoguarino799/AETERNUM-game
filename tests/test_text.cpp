#include <gtest/gtest.h>

#include "map/text.hpp"

using namespace aeternum;

TEST(Text, AsciiFoldRemovesDiacritics) {
    EXPECT_EQ(map::ascii_fold("Città di Castello"), "Citta di Castello");
    EXPECT_EQ(map::ascii_fold("Eğirdir"), "Egirdir");
    EXPECT_EQ(map::ascii_fold("Chambéry, Zürich, São Paulo, Łódź"), "Chambery, Zurich, Sao Paulo, Lodz");
    EXPECT_EQ(map::ascii_fold("Mar Glaciale Artico"), "Mar Glaciale Artico");
}

TEST(Text, AsciiFoldReplacesUnsupportedAndInvalid) {
    EXPECT_EQ(map::ascii_fold("北冰洋"), "???");
    EXPECT_EQ(map::ascii_fold(std::string("a\xff" "b")), "a?b");
    EXPECT_EQ(map::ascii_fold("l\xE2\x80\x99isola"), "l'isola");
    EXPECT_EQ(map::ascii_fold("tab\there"), "tab here");
}

TEST(Text, GroupThousands) {
    EXPECT_EQ(map::group_thousands(0), "0");
    EXPECT_EQ(map::group_thousands(999), "999");
    EXPECT_EQ(map::group_thousands(1000), "1.000");
    EXPECT_EQ(map::group_thousands(146751250), "146.751.250");
    EXPECT_EQ(map::group_thousands(-12345), "-12.345");
}

TEST(Text, FormatLonLat) {
    EXPECT_EQ(map::format_lonlat(12.33, 45.44), "45.44 N, 12.33 E");
    EXPECT_EQ(map::format_lonlat(-73.99, -0.5), "0.50 S, 73.99 W");
}

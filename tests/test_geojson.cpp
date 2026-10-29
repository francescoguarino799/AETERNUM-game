#include <gtest/gtest.h>

#include "geo/geojson.hpp"
#include "test_support.hpp"

using namespace aeternum;

namespace {

std::optional<geo::GeoJsonDocument> parse(const std::string& text, geo::IssueLog& log,
                                          std::vector<std::string> keep = {}) {
    geo::GeoJsonOptions options;
    options.keep_properties = std::move(keep);
    return geo::parse_geojson(text, options, "test.geojson", log);
}

}  // namespace

TEST(GeoJson, ReadsPolygonWithHoleAndProperties) {
    geo::IssueLog log;
    const auto doc = parse(R"({"type":"FeatureCollection","name":"lakes","features":[
        {"type":"Feature","properties":{"name":"Garda","scalerank":2,"note":null},
         "geometry":{"type":"Polygon","coordinates":[
            [[0,0],[10,0],[10,10],[0,10],[0,0]],
            [[4,4],[4,6],[6,6],[6,4],[4,4]]]}}]})",
                           log);
    ASSERT_TRUE(doc.has_value());
    EXPECT_EQ(doc->name, "lakes");
    ASSERT_EQ(doc->features.size(), 1u);
    const geo::Feature& f = doc->features[0];
    ASSERT_EQ(f.polygons.size(), 1u);
    EXPECT_EQ(f.polygons[0].outer.size(), 5u) << "closing point kept until validation";
    EXPECT_EQ(f.polygons[0].holes.size(), 1u);
    EXPECT_EQ(f.property("name"), "Garda");
    EXPECT_EQ(f.property("scalerank"), "2");
    EXPECT_EQ(f.properties.count("note"), 0u) << "null properties are skipped";
    EXPECT_EQ(log.items().size(), 0u);
}

TEST(GeoJson, ReadsMultiPolygonLinesAndPoints) {
    geo::IssueLog log;
    const auto doc = parse(R"({"type":"FeatureCollection","features":[
        {"type":"Feature","properties":{},"geometry":{"type":"MultiPolygon","coordinates":[
            [[[0,0],[1,0],[1,1],[0,0]]], [[[5,5],[6,5],[6,6],[5,5]]]]}},
        {"type":"Feature","properties":{},"geometry":{"type":"MultiLineString","coordinates":[[[0,0],[1,1]],[[2,2],[3,3],[4,4]]]}},
        {"type":"Feature","properties":{},"geometry":{"type":"LineString","coordinates":[[0,0],[1,1]]}},
        {"type":"Feature","properties":{},"geometry":{"type":"Point","coordinates":[12.5,41.9,30]}}]})",
                           log);
    ASSERT_TRUE(doc.has_value());
    ASSERT_EQ(doc->features.size(), 4u);
    EXPECT_EQ(doc->features[0].polygons.size(), 2u);
    EXPECT_EQ(doc->features[1].lines.size(), 2u);
    EXPECT_EQ(doc->features[1].lines[1].size(), 3u);
    EXPECT_EQ(doc->features[2].lines.size(), 1u);
    ASSERT_EQ(doc->features[3].points.size(), 1u);
    EXPECT_DOUBLE_EQ(doc->features[3].points[0].lon, 12.5) << "altitude is ignored";
}

TEST(GeoJson, KeepsOnlyRequestedProperties) {
    geo::IssueLog log;
    const auto doc = parse(R"({"type":"FeatureCollection","features":[{"type":"Feature",
        "properties":{"name":"A","name_de":"B","name_it":"C"},"geometry":{"type":"Point","coordinates":[0,0]}}]})",
                           log, {"name_it"});
    ASSERT_TRUE(doc.has_value());
    EXPECT_EQ(doc->features[0].properties.size(), 1u);
    EXPECT_EQ(doc->features[0].property("name_it"), "C");
}

TEST(GeoJson, InvalidJsonIsAnErrorNotACrash) {
    geo::IssueLog log;
    EXPECT_FALSE(parse(R"({"type":"FeatureCollection","features":[)", log).has_value());
    EXPECT_EQ(log.count("geojson.syntax"), 1u);
}

TEST(GeoJson, WrongTopLevelStructureIsAnError) {
    geo::IssueLog log;
    EXPECT_FALSE(parse(R"({"type":"Feature"})", log).has_value());
    EXPECT_EQ(log.count("geojson.structure"), 1u);
}

TEST(GeoJson, BadFeaturesAreSkippedAndReported) {
    geo::IssueLog log;
    const auto doc = parse(R"({"type":"FeatureCollection","features":[
        {"type":"Feature","properties":{},"geometry":null},
        {"type":"Feature","properties":{},"geometry":{"type":"Polygon","coordinates":[[[0,0],["x",1]]]}},
        {"type":"Feature","properties":{},"geometry":{"type":"Circle","coordinates":[0,0]}},
        {"type":"Feature","properties":{},"geometry":{"type":"Point","coordinates":[1,2]}}]})",
                           log);
    ASSERT_TRUE(doc.has_value());
    EXPECT_EQ(doc->features.size(), 1u) << "only the valid point survives";
    EXPECT_EQ(doc->features[0].index, 3u) << "source index is preserved";
    EXPECT_EQ(log.count("geojson.feature"), 3u);
}

TEST(GeoJson, MissingFileIsReported) {
    geo::IssueLog log;
    EXPECT_FALSE(geo::read_geojson_file("does/not/exist.geojson", {}, log).has_value());
    EXPECT_EQ(log.count("geojson.missing"), 1u);
}

TEST(GeoJson, ReadsFromDisk) {
    const auto dir = test::temp_dir("geojson");
    test::write_file(dir / "one.geojson",
                     R"({"type":"FeatureCollection","features":[{"type":"Feature","properties":{"featurecla":"Land"},
                        "geometry":{"type":"Polygon","coordinates":[[[0,0],[1,0],[1,1],[0,0]]]}}]})");
    geo::IssueLog log;
    const auto doc = geo::read_geojson_file(dir / "one.geojson", {}, log);
    ASSERT_TRUE(doc.has_value());
    EXPECT_EQ(doc->features[0].property("featurecla"), "Land");
}

#pragma once
// Transverse Mercator on the WGS84 ellipsoid (Krüger series, 6th order in n),
// used to read reference data published in UTM, such as the ISTAT
// boundaries (EPSG:32632, UTM zone 32N). Accuracy is well below a millimetre
// within a UTM zone and below a metre several thousand km from the central
// meridian.

#include <optional>
#include <string>
#include <string_view>

#include "geo/types.hpp"

namespace aeternum::geo {

struct TransverseMercator {
    double central_meridian = 9.0;  // degrees
    double scale = 0.9996;
    double false_easting = 500000.0;
    double false_northing = 0.0;
    double latitude_of_origin = 0.0;  // only 0 is supported (all UTM zones)

    [[nodiscard]] static TransverseMercator utm(int zone, bool north);
    [[nodiscard]] LonLat to_lonlat(double easting, double northing) const;
    [[nodiscard]] Vec2 to_projected(LonLat point) const;  // easting, northing
};

// Coordinate system of a shapefile, from its .prj (ESRI WKT).
struct CoordinateSystem {
    bool geographic = false;  // lon/lat degrees on WGS84
    TransverseMercator tm;    // when not geographic
    std::string name;         // as written in the .prj
};

// Supports WGS84 geographic and WGS84 Transverse Mercator (any UTM zone).
// Any other datum or projection returns nullopt with `error` set: reference
// data is never reprojected with a guessed transformation.
[[nodiscard]] std::optional<CoordinateSystem> parse_prj(std::string_view wkt, std::string& error);

}  // namespace aeternum::geo

#include "geo/transverse_mercator.hpp"

#include <array>
#include <cmath>
#include <numbers>
#include <regex>

namespace aeternum::geo {

namespace {

constexpr double kA = 6378137.0;
constexpr double kF = 1.0 / 298.257223563;
constexpr double kDeg = std::numbers::pi / 180.0;

struct Series {
    double n, rect;  // rectifying radius A
    std::array<double, 6> alpha, beta, delta;
};

// Krüger coefficients (Karney 2011, eqs. 35-36), truncated at n^6.
const Series& series() {
    static const Series s = [] {
        const double n = kF / (2.0 - kF);
        const double n2 = n * n, n3 = n2 * n, n4 = n3 * n, n5 = n4 * n, n6 = n5 * n;
        Series out{};
        out.n = n;
        out.rect = kA / (1.0 + n) * (1.0 + n2 / 4.0 + n4 / 64.0 + n6 / 256.0);
        out.alpha = {n / 2 - 2 * n2 / 3 + 5 * n3 / 16 + 41 * n4 / 180 - 127 * n5 / 288 + 7891 * n6 / 37800,
                     13 * n2 / 48 - 3 * n3 / 5 + 557 * n4 / 1440 + 281 * n5 / 630 - 1983433 * n6 / 1935360,
                     61 * n3 / 240 - 103 * n4 / 140 + 15061 * n5 / 26880 + 167603 * n6 / 181440,
                     49561 * n4 / 161280 - 179 * n5 / 168 + 6601661 * n6 / 7257600,
                     34729 * n5 / 80640 - 3418889 * n6 / 1995840,
                     212378941 * n6 / 319334400};
        out.beta = {n / 2 - 2 * n2 / 3 + 37 * n3 / 96 - n4 / 360 - 81 * n5 / 512 + 96199 * n6 / 604800,
                    n2 / 48 + n3 / 15 - 437 * n4 / 1440 + 46 * n5 / 105 - 1118711 * n6 / 3870720,
                    17 * n3 / 480 - 37 * n4 / 840 - 209 * n5 / 4480 + 5569 * n6 / 90720,
                    4397 * n4 / 161280 - 11 * n5 / 504 - 830251 * n6 / 7257600,
                    4583 * n5 / 161280 - 108847 * n6 / 3991680,
                    20648693 * n6 / 638668800};
        out.delta = {2 * n - 2 * n2 / 3 - 2 * n3 + 116 * n4 / 45 + 26 * n5 / 45 - 2854 * n6 / 675,
                     7 * n2 / 3 - 8 * n3 / 5 - 227 * n4 / 45 + 2704 * n5 / 315 + 2323 * n6 / 945,
                     56 * n3 / 15 - 136 * n4 / 35 - 1262 * n5 / 105 + 73814 * n6 / 2835,
                     4279 * n4 / 630 - 332 * n5 / 35 - 399572 * n6 / 14175,
                     4174 * n5 / 315 - 144838 * n6 / 6237,
                     601676 * n6 / 22275};
        return out;
    }();
    return s;
}

double number_after(const std::string& wkt, const std::string& key, bool& found) {
    const std::regex re("PARAMETER\\[\"" + key + "\",\\s*(-?[0-9.eE+-]+)\\]", std::regex::icase);
    std::smatch m;
    found = std::regex_search(wkt, m, re);
    return found ? std::stod(m[1].str()) : 0.0;
}

}  // namespace

TransverseMercator TransverseMercator::utm(int zone, bool north) {
    TransverseMercator tm;
    tm.central_meridian = -183.0 + 6.0 * zone;
    tm.false_northing = north ? 0.0 : 10000000.0;
    return tm;
}

LonLat TransverseMercator::to_lonlat(double easting, double northing) const {
    const Series& s = series();
    const double xi = (northing - false_northing) / (scale * s.rect);
    const double eta = (easting - false_easting) / (scale * s.rect);
    double xi1 = xi, eta1 = eta;
    for (int j = 1; j <= 6; ++j) {
        const double b = s.beta[static_cast<std::size_t>(j - 1)];
        xi1 -= b * std::sin(2 * j * xi) * std::cosh(2 * j * eta);
        eta1 -= b * std::cos(2 * j * xi) * std::sinh(2 * j * eta);
    }
    const double chi = std::asin(std::sin(xi1) / std::cosh(eta1));
    double phi = chi;
    for (int j = 1; j <= 6; ++j) phi += s.delta[static_cast<std::size_t>(j - 1)] * std::sin(2 * j * chi);
    const double lambda = std::atan2(std::sinh(eta1), std::cos(xi1));
    return {central_meridian + lambda / kDeg, phi / kDeg};
}

Vec2 TransverseMercator::to_projected(LonLat point) const {
    const Series& s = series();
    const double phi = point.lat * kDeg;
    const double lambda = (point.lon - central_meridian) * kDeg;
    const double e = std::sqrt(kF * (2.0 - kF));
    // Conformal latitude.
    const double t = std::sinh(std::atanh(std::sin(phi)) - e * std::atanh(e * std::sin(phi)));
    const double xi1 = std::atan2(t, std::cos(lambda));
    const double eta1 = std::atanh(std::sin(lambda) / std::sqrt(1.0 + t * t));
    double xi = xi1, eta = eta1;
    for (int j = 1; j <= 6; ++j) {
        const double a = s.alpha[static_cast<std::size_t>(j - 1)];
        xi += a * std::sin(2 * j * xi1) * std::cosh(2 * j * eta1);
        eta += a * std::cos(2 * j * xi1) * std::sinh(2 * j * eta1);
    }
    return {false_easting + scale * s.rect * eta, false_northing + scale * s.rect * xi};
}

std::optional<CoordinateSystem> parse_prj(std::string_view text, std::string& error) {
    const std::string wkt(text);
    CoordinateSystem cs;
    const std::regex name_re(R"(^\s*(PROJCS|GEOGCS)\["([^"]*)\")");
    std::smatch m;
    if (!std::regex_search(wkt, m, name_re)) {
        error = "not an ESRI WKT coordinate system";
        return std::nullopt;
    }
    cs.name = m[2].str();
    const bool wgs84 = wkt.find("D_WGS_1984") != std::string::npos || wkt.find("WGS_1984") != std::string::npos ||
                       wkt.find("WGS 84") != std::string::npos;
    if (!wgs84 || wkt.find("6378137") == std::string::npos) {
        error = "datum is not WGS84 (" + cs.name + "): a datum transformation would be needed";
        return std::nullopt;
    }
    if (m[1].str() == "GEOGCS") {
        cs.geographic = true;
        return cs;
    }
    if (wkt.find("Transverse_Mercator") == std::string::npos) {
        error = "projection is not Transverse Mercator (" + cs.name + ")";
        return std::nullopt;
    }
    bool ok = true, found = false;
    cs.tm.false_easting = number_after(wkt, "False_Easting", found);
    ok = ok && found;
    cs.tm.false_northing = number_after(wkt, "False_Northing", found);
    ok = ok && found;
    cs.tm.central_meridian = number_after(wkt, "Central_Meridian", found);
    ok = ok && found;
    cs.tm.scale = number_after(wkt, "Scale_Factor", found);
    ok = ok && found;
    cs.tm.latitude_of_origin = number_after(wkt, "Latitude_Of_Origin", found);
    if (!ok) {
        error = "incomplete Transverse Mercator parameters in " + cs.name;
        return std::nullopt;
    }
    if (cs.tm.latitude_of_origin != 0.0) {
        error = "latitude of origin other than 0 is not supported";
        return std::nullopt;
    }
    if (wkt.find("UNIT[\"Meter\",1.0]") == std::string::npos && wkt.find("UNIT[\"metre\",1") == std::string::npos) {
        error = "projected unit is not the metre";
        return std::nullopt;
    }
    return cs;
}

}  // namespace aeternum::geo

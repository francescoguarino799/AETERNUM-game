#include "geo/projection.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace aeternum::geo {

Equirectangular::Equirectangular(double standard_parallel_deg)
    : scale_x_(std::cos(standard_parallel_deg * std::numbers::pi / 180.0)) {}

Vec2 Equirectangular::forward(LonLat p) const { return Vec2{p.lon * scale_x_, p.lat}; }

LonLat Equirectangular::inverse(Vec2 p) const {
    return LonLat{p.x / scale_x_, std::clamp(p.y, -90.0, 90.0)};
}

double wrap_longitude(double lon) {
    double wrapped = std::fmod(lon + 180.0, 360.0);
    if (wrapped < 0.0) wrapped += 360.0;
    return wrapped - 180.0;
}

std::unique_ptr<Projection> make_default_projection() { return std::make_unique<Equirectangular>(0.0); }

}  // namespace aeternum::geo

#pragma once
// Map projections. The renderer and the picking code only talk to the
// Projection interface, so another projection can be added without touching
// them (geometry is stored in lon/lat and projected when uploaded).

#include <memory>
#include <string_view>

#include "geo/types.hpp"

namespace aeternum::geo {

class Projection {
public:
    virtual ~Projection() = default;
    [[nodiscard]] virtual std::string_view name() const = 0;
    [[nodiscard]] virtual Vec2 forward(LonLat p) const = 0;
    [[nodiscard]] virtual LonLat inverse(Vec2 p) const = 0;
    // Projected width of the full 360 degrees, used for east-west wrapping.
    [[nodiscard]] virtual double world_width() const = 0;
    // Projected y of the north / south edges of the map.
    [[nodiscard]] virtual double max_y() const = 0;
    [[nodiscard]] virtual double min_y() const = 0;
};

// Plate carree with an optional standard parallel:
//   x = lon * cos(phi0),  y = lat   (both in degrees)
// phi0 = 0 is the plain equirectangular projection.
class Equirectangular final : public Projection {
public:
    explicit Equirectangular(double standard_parallel_deg = 0.0);
    [[nodiscard]] std::string_view name() const override { return "equirectangular"; }
    [[nodiscard]] Vec2 forward(LonLat p) const override;
    [[nodiscard]] LonLat inverse(Vec2 p) const override;
    [[nodiscard]] double world_width() const override { return 360.0 * scale_x_; }
    [[nodiscard]] double max_y() const override { return 90.0; }
    [[nodiscard]] double min_y() const override { return -90.0; }

private:
    double scale_x_;
};

// Wraps a longitude into [-180, 180).
[[nodiscard]] double wrap_longitude(double lon);

[[nodiscard]] std::unique_ptr<Projection> make_default_projection();

}  // namespace aeternum::geo

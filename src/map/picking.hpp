#pragma once
// Point picking on a fill layer: uniform grid over feature bounds, then an
// exact point-in-polygon test (holes respected) on the candidates.

#include <cstdint>
#include <optional>
#include <vector>

#include "geo/map_layer.hpp"

namespace aeternum::map {

class FeatureIndex {
public:
    FeatureIndex() = default;
    explicit FeatureIndex(const geo::MapLayer& layer, double cell_degrees = 2.0);

    // Returns the feature containing `point` (longitude is wrapped first).
    // When several overlap (e.g. a gulf inside a sea), the smallest wins.
    [[nodiscard]] std::optional<std::uint32_t> pick(geo::LonLat point) const;

    [[nodiscard]] bool feature_contains(std::uint32_t feature, geo::LonLat point) const;
    [[nodiscard]] const geo::MapLayer* layer() const { return layer_; }

private:
    [[nodiscard]] std::size_t cell_of(double lon, double lat) const;

    const geo::MapLayer* layer_ = nullptr;
    double cell_ = 2.0;
    std::size_t columns_ = 0;
    std::size_t rows_ = 0;
    std::vector<std::vector<std::uint32_t>> cells_;
};

}  // namespace aeternum::map

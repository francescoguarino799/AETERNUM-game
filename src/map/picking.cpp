#include "map/picking.hpp"

#include <algorithm>
#include <cmath>

#include "geo/projection.hpp"

namespace aeternum::map {

namespace {

bool point_in_range(const geo::MapLayer& layer, const geo::RingRange& ring, geo::LonLat p) {
    bool inside = false;
    const std::uint32_t n = ring.count;
    for (std::uint32_t i = 0, j = n - 1; i < n; j = i++) {
        const geo::LonLat a = layer.vertex(ring.first + i);
        const geo::LonLat b = layer.vertex(ring.first + j);
        if ((a.lat > p.lat) != (b.lat > p.lat)) {
            const double x = (b.lon - a.lon) * (p.lat - a.lat) / (b.lat - a.lat) + a.lon;
            if (p.lon < x) inside = !inside;
        }
    }
    return inside;
}

}  // namespace

FeatureIndex::FeatureIndex(const geo::MapLayer& layer, double cell_degrees) : layer_(&layer), cell_(cell_degrees) {
    columns_ = static_cast<std::size_t>(std::ceil(360.0 / cell_));
    rows_ = static_cast<std::size_t>(std::ceil(180.0 / cell_));
    cells_.assign(columns_ * rows_, {});
    for (std::uint32_t f = 0; f < layer.features.size(); ++f) {
        const geo::Bounds& b = layer.features[f].bounds;
        if (b.empty()) continue;
        const std::size_t c0 = cell_of(b.min_lon, b.min_lat) % columns_;
        const std::size_t c1 = cell_of(b.max_lon, b.max_lat) % columns_;
        const std::size_t r0 = cell_of(b.min_lon, b.min_lat) / columns_;
        const std::size_t r1 = cell_of(b.max_lon, b.max_lat) / columns_;
        for (std::size_t r = r0; r <= r1; ++r) {
            for (std::size_t c = c0; c <= c1; ++c) cells_[r * columns_ + c].push_back(f);
        }
    }
}

std::size_t FeatureIndex::cell_of(double lon, double lat) const {
    const auto column = static_cast<std::size_t>(
        std::clamp(std::floor((lon + 180.0) / cell_), 0.0, static_cast<double>(columns_ - 1)));
    const auto row = static_cast<std::size_t>(
        std::clamp(std::floor((lat + 90.0) / cell_), 0.0, static_cast<double>(rows_ - 1)));
    return row * columns_ + column;
}

bool FeatureIndex::feature_contains(std::uint32_t feature, geo::LonLat point) const {
    const geo::MapFeature& f = layer_->features[feature];
    if (!f.bounds.contains(point)) return false;
    // Rings are stored as: outer, its holes, next outer, its holes, ...
    bool in_current_outer = false;
    for (std::uint32_t r = f.ring_first; r < f.ring_first + f.ring_count; ++r) {
        const geo::RingRange& ring = layer_->rings[r];
        if (!ring.hole) {
            if (in_current_outer) return true;  // previous polygon matched, no hole excluded it
            in_current_outer = point_in_range(*layer_, ring, point);
        } else if (in_current_outer && point_in_range(*layer_, ring, point)) {
            in_current_outer = false;  // inside a hole of this polygon
        }
    }
    return in_current_outer;
}

std::optional<std::uint32_t> FeatureIndex::pick(geo::LonLat point) const {
    if (layer_ == nullptr || cells_.empty()) return std::nullopt;
    point.lon = geo::wrap_longitude(point.lon);
    std::optional<std::uint32_t> best;
    double best_area = 0.0;
    for (const std::uint32_t f : cells_[cell_of(point.lon, point.lat)]) {
        if (!feature_contains(f, point)) continue;
        const double area = layer_->features[f].area_km2;
        if (!best || area < best_area) {
            best = f;
            best_area = area;
        }
    }
    return best;
}

}  // namespace aeternum::map

#pragma once
// A map layer as the engine consumes it: flat buffers ready for the GPU plus
// per-feature ranges for picking and highlighting. Built once by the importer,
// stored in the binary cache, never rebuilt per frame.

#include <cstdint>
#include <string>
#include <vector>

#include "geo/types.hpp"

namespace aeternum::geo {

enum class LayerKind : std::uint8_t { Fill = 0, Line = 1 };

// A contiguous run of vertices in MapLayer::coords forming one ring (Fill
// layers) or one polyline (Line layers).
struct RingRange {
    std::uint32_t first = 0;
    std::uint32_t count = 0;
    bool hole = false;
};

struct MapFeature {
    std::string key;       // stable id, unique in the layer
    std::string name;      // display name (may be empty)
    std::string category;  // source class, e.g. "Land", "Minor island", "Lake"
    Bounds bounds;
    double area_km2 = 0.0;
    std::uint32_t ring_first = 0, ring_count = 0;        // into rings
    std::uint32_t fill_first = 0, fill_count = 0;        // into fill_indices
    std::uint32_t outline_first = 0, outline_count = 0;  // into outline_indices
};

struct MapLayer {
    std::string id;
    LayerKind kind = LayerKind::Fill;
    std::vector<MapFeature> features;
    std::vector<float> coords;                  // lon, lat interleaved
    std::vector<RingRange> rings;
    std::vector<std::uint32_t> fill_indices;    // triangles (Fill layers)
    std::vector<std::uint32_t> outline_indices; // line segment pairs

    [[nodiscard]] std::uint32_t vertex_count() const { return static_cast<std::uint32_t>(coords.size() / 2); }
    [[nodiscard]] LonLat vertex(std::uint32_t i) const {
        return LonLat{coords[2 * static_cast<std::size_t>(i)], coords[2 * static_cast<std::size_t>(i) + 1]};
    }
};

}  // namespace aeternum::geo

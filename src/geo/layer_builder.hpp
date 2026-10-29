#pragma once
// Turns validated geometry into a MapLayer: triangulates polygons (earcut,
// holes supported) and builds outline segments.

#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "geo/map_layer.hpp"
#include "geo/types.hpp"

namespace aeternum::geo {

class LayerBuilder {
public:
    LayerBuilder(std::string id, LayerKind kind);

    // Adds one feature made of `polygons`. Returns its index in the layer.
    // Edges lying on the +/-180 cut or on a pole are omitted from the outline:
    // they are artefacts of the projection, not coastline.
    std::uint32_t add_polygons(std::string key, std::string name, std::string category,
                               const MultiPolygon& polygons, IssueLog& log);

    std::uint32_t add_lines(std::string key, std::string name, std::string category,
                            const std::vector<LineString>& lines);

    [[nodiscard]] std::size_t feature_count() const { return layer_.features.size(); }
    [[nodiscard]] MapLayer finish() { return std::move(layer_); }

private:
    std::uint32_t push_vertex(LonLat p);
    MapLayer layer_;
};

// Triangulates one polygon in lon/lat. Returns triangle vertex indices into the
// polygon's vertices taken in order outer, hole 0, hole 1, ...
[[nodiscard]] std::vector<std::uint32_t> triangulate(const Polygon& polygon);

// Sum of triangle areas (deg^2) for indices produced by triangulate().
[[nodiscard]] double triangulated_area_deg2(const Polygon& polygon, const std::vector<std::uint32_t>& indices);

}  // namespace aeternum::geo

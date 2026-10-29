#pragma once
// Province shapes from real land geometry.
//
// Inside a set's extent, land is clipped from the Natural Earth polygons.
// Each seed is attached to one landmass (the one containing it, or the
// nearest if the seed lies in water). On every landmass the land is split
// among its own seeds by Voronoi cells (longitude scaled by cos(latitude) at
// the extent's centre), so provinces never jump across straits; landmasses
// without seeds go whole to the nearest seed. Coasts and islands therefore come
// from the dataset; only inland borders between provinces are generated, as a
// provisional, documented approximation until historical borders are drawn.

#include <string>
#include <utility>
#include <vector>

#include "geo/issues.hpp"
#include "geo/types.hpp"

namespace aeternum::world {

// Input of the draft generator: seeds inside an extent. (Official province
// geometries live in src/provinces; this is only the algorithm.)
struct ProvinceDefinition {
    std::string id;
    std::string name;
    geo::LonLat seed;
};

struct ProvinceSet {
    std::string id;
    geo::MultiPolygon extent;
    std::vector<ProvinceDefinition> provinces;
};

struct ProvinceShape {
    std::size_t definition = 0;  // index into ProvinceSet::provinces
    geo::MultiPolygon geometry;
};

// `land` = all land polygons (any extent); only those touching the extent are used.
[[nodiscard]] std::vector<ProvinceShape> partition_provinces(const ProvinceSet& set, const geo::MultiPolygon& land,
                                                             geo::IssueLog& log);

// Pairs (i, j), i < j, of shapes sharing a land border longer than about
// 3 * tolerance degrees. Corner contacts and sea gaps do not count.
[[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> land_adjacency(
    const std::vector<geo::MultiPolygon>& shapes, double tolerance_deg = 0.005);

}  // namespace aeternum::world

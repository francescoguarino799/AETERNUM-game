#pragma once
// generation.method "sea_zones" (docs/seas.md): sea zones from the real water.
//
//   water      the world minus Natural Earth 1:10m land and minor islands
//              (the land has one hole, the Caspian: it is water too)
//   features   Natural Earth marine polygons (oceans, seas, gulfs, straits);
//              each one is cut to the water and to the features already taken
//              (smallest first, so a gulf inside a sea keeps its water)
//   zones      set.json lists the zones and the features each one is made of;
//              zones naming the same feature split it among their seeds by
//              Voronoi cells (a gameplay convention for the large oceans)
//   residue    water of unlisted features and water no feature covers joins
//              the zone with which it shares the longest boundary
//
// Zone ids come from set.json and never from the geometry, so regenerating
// keeps them. Only automatic drafts are regenerated; other zones keep their
// water, which is removed from the rest.

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "geo/issues.hpp"
#include "geo/types.hpp"
#include "geodata/geodata.hpp"
#include "provinces/generate.hpp"
#include "provinces/model.hpp"

namespace aeternum::provinces {

struct MarineFeature {
    std::string name;      // English name (Natural Earth "name")
    std::string category;  // Natural Earth "featurecla"
    geo::MultiPolygon geometry;
};

// Natural Earth marine polygons of a manifest dataset (cleaned and split at
// the antimeridian like every other polygon of the project).
[[nodiscard]] std::optional<std::vector<MarineFeature>> load_marine_features(const geodata::Paths& paths, const std::string& dataset_id,
                                                                           geo::IssueLog& log);

// Splits `area` among the seeds: cell k is the part closer to seed k than to
// the others, with longitude scaled by max(0.5, cos(mean seed latitude)).
// Areas across the antimeridian are handled. Cells are cut one after the
// other from what is left, so they share their boundaries exactly.
[[nodiscard]] std::vector<geo::MultiPolygon> voronoi_split(const geo::MultiPolygon& area, const std::vector<geo::LonLat>& seeds);

struct SeaGenerateStats {
    double water_km2 = 0;
    double features_km2 = 0;        // water inside the listed features
    double residue_km2 = 0;         // water joined to a neighbouring zone
    double unassigned_km2 = 0;      // water no zone could take (reported)
    std::size_t residue_pieces = 0;
    std::size_t unassigned_pieces = 0;
    std::vector<std::string> unknown_features;  // named in set.json, missing in the data
};

[[nodiscard]] GenerateResult generate_sea_zones(const Dataset& input, const geo::MultiPolygon& land,
                                                const std::vector<MarineFeature>& features, const std::set<std::string>& taken_ids,
                                                const GenerateOptions& options, SeaGenerateStats* stats = nullptr);

}  // namespace aeternum::provinces

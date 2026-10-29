#pragma once
// One view of where a province comes from, built from the source registry
// (data/sources/registry.json) and the provenance file of its set
// (data/provenance/province_sets/<set>.json). Nothing is copied: licences and
// source reviews are read from the registry every time, so a source that is
// approved or excluded later changes this view without touching the province.
//
// Three statuses are kept apart on purpose:
//   boundary_status  review of the province geometry (provinces.geojson)
//   source review    review of each registry entry (registry.json)
//   claim review     review of each attribute claim (provenance file)

#include <optional>
#include <string>
#include <vector>

#include "provinces/model.hpp"
#include "sources/model.hpp"

namespace aeternum::provinces {

// A source cited for the geometry, resolved against the registry.
struct GeometrySourceUse {
    sources::Citation citation;
    const sources::Source* source = nullptr;  // null: not in the registry
    bool version_differs = false;             // citation pins a version the registry no longer describes
};

enum class AttributeProvenance {
    Explicit,  // a claim for this province and field
    Default,   // only the file's blanket "defaults" claim
    Missing,   // no provenance file, or no claim and no defaults
};

struct AttributeSource {
    std::string field;  // "name", "names.la", "region_id", ...
    AttributeProvenance state = AttributeProvenance::Missing;
    const sources::Claim* claim = nullptr;  // the claim used (explicit or defaults)
};

struct ProvinceProvenance {
    std::string province_id;
    sources::ReviewStatus boundary_status = sources::ReviewStatus::Draft;
    GeometrySource geometry_source = GeometrySource::GeneratedDraft;
    std::vector<GeometrySourceUse> geometry;
    std::vector<AttributeSource> attributes;
    // True only for a historical reconstruction, verified by a person, whose
    // every geometry source is a person-approved registry entry with a
    // verified compatible licence. A modern or generated geometry never is.
    bool historically_verified = false;
    std::vector<std::string> uncertainties;  // readable reasons, in order of importance
};

[[nodiscard]] ProvinceProvenance provenance_of(const Province& province, const sources::Registry& registry,
                                               const sources::ProvenanceFile* file);

[[nodiscard]] std::string_view to_string(AttributeProvenance v);

}  // namespace aeternum::provinces

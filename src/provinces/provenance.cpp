#include "provinces/provenance.hpp"

namespace aeternum::provinces {

using sources::LicenseStatus;
using sources::ReviewStatus;

std::string_view to_string(AttributeProvenance v) {
    switch (v) {
        case AttributeProvenance::Explicit: return "explicit";
        case AttributeProvenance::Default: return "default";
        case AttributeProvenance::Missing: return "missing";
    }
    return "?";
}

ProvinceProvenance provenance_of(const Province& p, const sources::Registry& registry, const sources::ProvenanceFile* file) {
    ProvinceProvenance out;
    out.province_id = p.id;
    out.boundary_status = p.boundary_status;
    out.geometry_source = p.geometry_source;

    bool all_sources_approved = !p.source_refs.empty();
    for (const sources::Citation& c : p.source_refs) {
        GeometrySourceUse use;
        use.citation = c;
        use.source = registry.find(c.source);
        if (use.source == nullptr) {
            out.uncertainties.push_back("geometry source '" + c.source + "' is not in the registry");
            all_sources_approved = false;
        } else {
            use.version_differs = !c.dataset_version.empty() && c.dataset_version != use.source->dataset_version;
            if (use.version_differs) {
                out.uncertainties.push_back("geometry derived from " + c.source + " " + c.dataset_version +
                                            ", registry describes " + use.source->dataset_version);
            }
            if (use.source->license.status != LicenseStatus::VerifiedCompatible) {
                out.uncertainties.push_back("licence of '" + c.source + "' is " +
                                            std::string(sources::to_string(use.source->license.status)));
            }
            if (use.source->review.status != ReviewStatus::Verified) {
                out.uncertainties.push_back("source '" + c.source + "' is not approved by a person (" +
                                            std::string(sources::to_string(use.source->review.status)) + ")");
            }
            all_sources_approved = all_sources_approved && use.source->review.status == ReviewStatus::Verified &&
                                   use.source->license.status == LicenseStatus::VerifiedCompatible;
        }
        out.geometry.push_back(use);
    }
    if (p.source_refs.empty()) out.uncertainties.push_back("no geometry source recorded");
    if (p.geometry_source == GeometrySource::GeneratedDraft) {
        out.uncertainties.push_back("generated draft: inland borders are algorithmic, not historical");
    }
    if (p.boundary_status != ReviewStatus::Verified) {
        out.uncertainties.push_back("boundary not approved (" + std::string(sources::to_string(p.boundary_status)) + ")");
    }
    out.historically_verified = p.geometry_source == GeometrySource::HistoricalReconstruction &&
                                p.boundary_status == ReviewStatus::Verified && all_sources_approved;

    std::vector<std::string> fields = {"name", "region_id", "continent_id"};
    for (const NameVariant& n : p.names) fields.push_back("names." + n.lang);
    const std::string subject = "province:" + p.id;
    for (const std::string& field : fields) {
        AttributeSource a;
        a.field = field;
        if (file != nullptr) {
            for (const sources::Claim& c : file->claims) {
                if (c.subject == subject && c.field == field) {
                    a.state = AttributeProvenance::Explicit;
                    a.claim = &c;
                    break;
                }
            }
            if (a.claim == nullptr && file->defaults) {
                a.state = AttributeProvenance::Default;
                a.claim = &*file->defaults;
            }
        }
        if (a.state == AttributeProvenance::Missing) out.uncertainties.push_back("no provenance for '" + field + "'");
        out.attributes.push_back(a);
    }
    return out;
}

}  // namespace aeternum::provinces

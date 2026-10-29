#include "provinces/edit.hpp"

#include <algorithm>

#include "geo/geometry.hpp"
#include "provinces/io.hpp"

namespace aeternum::provinces {

using sources::ReviewStatus;

std::string record_edits(Dataset& d, const std::string& by, const std::string& note, const std::string& today,
                         std::vector<EditRecord>& edited) {
    if (by.empty()) return "--by is required (github:<user> or person:<name>)";
    if (note.empty()) return "--note is required: say what changed and why";
    if (today.size() != 10) return "a date (YYYY-MM-DD) is required";
    std::vector<EditRecord> records;
    for (Province& p : d.provinces) {
        const std::string current = geometry_hash(p.geometry);
        if (current == p.revision.geometry_hash) continue;
        EditRecord record;
        record.id = p.id;
        record.previous_status = std::string(sources::to_string(p.boundary_status));
        record.area_before_km2 = p.area_km2.value_or(0.0);
        record.area_after_km2 = geo::area_km2(p.geometry);

        // A changed geometry is no longer the one that was reviewed.
        std::optional<ReviewStatus> reopen;
        if (p.boundary_status == ReviewStatus::Verified || p.boundary_status == ReviewStatus::InReview) {
            reopen = ReviewStatus::NeedsRevision;
        } else if (p.boundary_status == ReviewStatus::Rejected) {
            reopen = ReviewStatus::Draft;
        }
        if (reopen) {
            p.revision.history.push_back(HistoryEvent{today, by, HistoryAction::Review, p.boundary_status, *reopen,
                                                      "geometry changed: " + note, current, {}});
            p.boundary_status = *reopen;
        }
        if (p.generation_method == GenerationMethod::Automatic && !p.revision.geometry_hash.empty()) {
            p.generation_method = GenerationMethod::ManualCorrected;
            if (p.geometry_source == GeometrySource::GeneratedDraft) p.geometry_source = GeometrySource::GameplayApproximation;
        }
        p.revision.history.push_back(HistoryEvent{today, by, HistoryAction::Edit, std::nullopt, std::nullopt, note, current, {}});
        p.revision.geometry_hash = current;
        p.area_km2 = record.area_after_km2;
        // The file is rewritten canonically: closing points restored.
        p.raw_geometry = closed_rings(p.geometry);
        record.new_status = std::string(sources::to_string(p.boundary_status));
        records.push_back(record);
    }
    edited = std::move(records);
    return {};
}

std::string apply_review(Dataset& d, const std::string& id, ReviewStatus to, const std::string& by,
                         const std::string& note, const std::string& today, const Report& validation) {
    Province* p = d.find(id);
    if (p == nullptr) return "no province '" + id + "' in set '" + d.set.id + "'";
    if (by.empty()) return "--by is required";
    if (today.size() != 10) return "a date (YYYY-MM-DD) is required";
    const ReviewStatus from = p->boundary_status;
    if (!sources::is_transition_allowed(from, to)) {
        return "transition '" + std::string(sources::to_string(from)) + "' -> '" + std::string(sources::to_string(to)) +
               "' is not allowed";
    }
    const std::string current = geometry_hash(p->geometry);
    if (current != p->revision.geometry_hash) return "the geometry has unrecorded edits: run record-edits first";
    if (to == ReviewStatus::Verified) {
        if (!sources::is_human_reviewer(by)) return "only a person (github:<user> or person:<name>) can verify";
        for (const Issue& issue : validation.issues()) {
            if (issue.level == Level::Error && (issue.province == id || issue.province.empty())) {
                return "cannot verify while the validator reports errors: " + issue.code + " (" + issue.message + ")";
            }
        }
        if (p->generation_method == GenerationMethod::Automatic && note.empty()) {
            return "an automatic geometry needs a --note explaining how the reviewer checked the boundary";
        }
        for (const HistoryEvent& e : p->revision.history) {
            if (e.action != HistoryAction::Review && e.by == by && e.geometry_hash == current) {
                return "the author of the current geometry cannot also verify it: ask another person";
            }
        }
    }
    if ((to == ReviewStatus::NeedsRevision || to == ReviewStatus::Rejected) && note.empty()) {
        return "--note is required: explain what must change";
    }
    p->revision.history.push_back(HistoryEvent{today, by, HistoryAction::Review, from, to, note, current, {}});
    p->boundary_status = to;
    if (to == ReviewStatus::Verified) p->revision.verified_geometry_hash = current;
    return {};
}

std::string replace_geometry(Dataset& d, const std::string& id, const geo::MultiPolygon& raw) {
    Province* p = d.find(id);
    if (p == nullptr) return "no province '" + id + "' in set '" + d.set.id + "'";
    if (raw.empty()) return "the new geometry is empty";
    p->raw_geometry = raw;
    p->geometry = open_rings(raw);
    p->geometry_type = "MultiPolygon";
    return {};
}

std::string rename_province(Dataset& d, const std::string& id, const std::string& new_name, const std::string& by,
                            const std::string& note, const std::string& today) {
    Province* p = d.find(id);
    if (p == nullptr) return "no province '" + id + "' in set '" + d.set.id + "'";
    if (new_name.empty()) return "the new name is empty";
    if (by.empty()) return "--by is required";
    if (today.size() != 10) return "a date (YYYY-MM-DD) is required";
    if (new_name == p->name) return "the name is already '" + new_name + "'";
    const std::string old_name = p->name;
    p->name = new_name;
    p->revision.history.push_back(HistoryEvent{today, by, HistoryAction::Rename, std::nullopt, std::nullopt,
                                               "'" + old_name + "' -> '" + new_name + "'" + (note.empty() ? "" : ": " + note),
                                               p->revision.geometry_hash, {}});
    derive_dates(*p);
    return {};
}

std::string retire_province(Dataset& d, const std::string& id, RetireReason reason,
                            const std::vector<std::string>& successors, const std::string& by, const std::string& note,
                            const std::string& today) {
    const Province* p = d.find(id);
    if (p == nullptr) return "no active province '" + id + "' in set '" + d.set.id + "'";
    if (by.empty()) return "--by is required";
    if (note.empty()) return "--note is required: say why the id is retired";
    if (today.size() != 10) return "a date (YYYY-MM-DD) is required";
    if (reason != RetireReason::Retire && successors.empty()) {
        return std::string(to_string(reason)) + " needs --successors (the provinces that take over the land)";
    }
    for (const std::string& s : successors) {
        if (s == id) return "a province cannot succeed itself";
        if (d.find(s) == nullptr) return "successor '" + s + "' is not an active province: draw it first";
    }
    if (p->boundary_status == ReviewStatus::Verified && !sources::is_human_reviewer(by)) {
        return "a verified province can be retired only by a person (github:<user> or person:<name>)";
    }
    RetiredProvince tomb;
    tomb.id = p->id;
    tomb.name = p->name;
    tomb.at = today;
    tomb.by = by;
    tomb.reason = reason;
    tomb.successors = successors;
    tomb.note = note;
    tomb.last_geometry_hash = p->revision.geometry_hash;
    for (const std::string& s : successors) {
        Province* successor = d.find(s);
        if (std::find(successor->predecessors.begin(), successor->predecessors.end(), id) == successor->predecessors.end()) {
            successor->predecessors.push_back(id);
        }
    }
    d.provinces.erase(std::find_if(d.provinces.begin(), d.provinces.end(), [&](const Province& q) { return q.id == id; }));
    d.retired.push_back(std::move(tomb));
    return {};
}

std::vector<std::string> affected_neighbours(const std::vector<Adjacency>& adjacency, const std::string& id) {
    std::vector<std::string> out;
    for (const Adjacency& a : adjacency) {
        if (a.a == id) out.push_back(a.b + " (" + std::string(to_string(a.type)) + ")");
        else if (a.b == id) out.push_back(a.a + " (" + std::string(to_string(a.type)) + ")");
    }
    return out;
}

}  // namespace aeternum::provinces

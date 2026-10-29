#pragma once
// Recording edits and reviews of province geometries.

#include <string>
#include <vector>

#include "provinces/checks.hpp"
#include "provinces/model.hpp"
#include "provinces/report.hpp"

namespace aeternum::provinces {

struct EditRecord {
    std::string id;
    std::string previous_status;
    std::string new_status;
    double area_before_km2 = 0.0;  // area at the last recorded edit (if known)
    double area_after_km2 = 0.0;
};

// Finds every province whose geometry differs from its recorded hash and
// records the edit: author, note, new hash; automatic geometries become
// manual_corrected; verified or in_review ones return to needs_revision.
// Returns "" or an error (nothing is changed on error).
[[nodiscard]] std::string record_edits(Dataset& dataset, const std::string& by, const std::string& note,
                                       const std::string& today, std::vector<EditRecord>& edited);

// Applies one review transition. `validation` must be a fresh validation of
// the dataset: a province with blocking errors cannot be verified.
[[nodiscard]] std::string apply_review(Dataset& dataset, const std::string& id, sources::ReviewStatus to,
                                       const std::string& by, const std::string& note, const std::string& today,
                                       const Report& validation);

// Replaces the geometry of a province (the edit still has to be recorded).
[[nodiscard]] std::string replace_geometry(Dataset& dataset, const std::string& id, const geo::MultiPolygon& raw);

// Changes the main name; the id stays. Records a "rename" event (no review
// is reopened: the geometry did not change).
[[nodiscard]] std::string rename_province(Dataset& dataset, const std::string& id, const std::string& new_name,
                                          const std::string& by, const std::string& note, const std::string& today);

// Retires an id for good (split, merge, replace or plain retirement): the
// province leaves the active list, a tombstone keeps its id, last name and
// geometry hash, and every successor lists it in 'predecessors'. Successors
// must already exist (draw them first). Verified provinces need a human.
[[nodiscard]] std::string retire_province(Dataset& dataset, const std::string& id, RetireReason reason,
                                          const std::vector<std::string>& successors, const std::string& by,
                                          const std::string& note, const std::string& today);

// Provinces that border or touch `id`, or were within strait range.
[[nodiscard]] std::vector<std::string> affected_neighbours(const std::vector<Adjacency>& adjacency, const std::string& id);

}  // namespace aeternum::provinces

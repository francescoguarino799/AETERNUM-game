#pragma once
// Editing session on one official province set (docs/editor.md).
//
// Pure logic, no window: the game maps mouse and keys to these calls, and
// the tests drive them directly. Every change is an undoable step on the
// whole set (shared borders move both provinces). Nothing touches the disk
// until save(), which first copies the current file into backups/, then
// records the edits (author, note, hashes, review status) exactly as the
// command-line workflow does, and writes the file atomically.
//
// Protection: a verified province can be edited only after unlock(); saving
// it returns it to needs_revision. A manual edit never makes a geometry
// historical: the geometry_source says what it is.

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "editor/reference.hpp"
#include "provinces/edit.hpp"
#include "provinces/model.hpp"

namespace aeternum::editor {

struct VertexRef {
    std::size_t part = 0;
    std::size_t ring = 0;  // 0 = outer ring, 1.. = holes
    std::size_t index = 0;
    friend bool operator==(const VertexRef&, const VertexRef&) = default;
};

enum class Severity { Info, Warning, Error };

struct Message {
    Severity severity = Severity::Info;
    std::string text;
};

struct SaveResult {
    bool ok = false;
    std::string message;
    std::filesystem::path backup;  // copy of the file before this save
    std::vector<provinces::EditRecord> edited;
};

class EditSession {
public:
    // `author` is recorded in the history ("github:<user>", "person:<name>"; an
    // assistant may edit but never verify). `today` is YYYY-MM-DD.
    EditSession(provinces::Dataset dataset, std::string author, std::string today);

    [[nodiscard]] const provinces::Dataset& dataset() const { return dataset_; }
    [[nodiscard]] const std::string& author() const { return author_; }

    // --- selection ---------------------------------------------------------
    // Starts editing a province. Refused for a verified province that was not
    // unlocked first.
    [[nodiscard]] bool begin(const std::string& province_id, std::string& error);
    // Explicit action needed before a verified geometry can change.
    void unlock(const std::string& province_id);
    [[nodiscard]] bool is_unlocked(const std::string& province_id) const;
    [[nodiscard]] const provinces::Province* current() const;
    [[nodiscard]] const std::string& current_id() const { return current_; }
    void end() { current_.clear(); selected_.reset(); }

    // --- vertices (tolerances in degrees, as seen on the equirectangular map)
    [[nodiscard]] std::optional<VertexRef> pick_vertex(geo::LonLat point, double tolerance) const;
    void select(std::optional<VertexRef> vertex) { selected_ = vertex; }
    [[nodiscard]] std::optional<VertexRef> selected() const { return selected_; }
    [[nodiscard]] std::optional<geo::LonLat> vertex_position(VertexRef v) const;

    // Dragging: one undo step for the whole drag. With `shared`, vertices of
    // other provinces at the same position move too (shared borders stay shared).
    [[nodiscard]] bool begin_drag(VertexRef vertex, bool shared, std::string& error);
    void drag_to(geo::LonLat point);
    void end_drag();
    [[nodiscard]] bool dragging() const { return drag_.has_value(); }

    [[nodiscard]] bool move_vertex(VertexRef vertex, geo::LonLat to, bool shared, std::string& error);
    // Inserts a vertex on the nearest edge of the current province (within
    // `tolerance`), also in neighbours that share that edge when `shared`.
    [[nodiscard]] std::optional<VertexRef> insert_vertex(geo::LonLat point, double tolerance, bool shared,
                                                         std::string& error);
    [[nodiscard]] bool delete_vertex(VertexRef vertex, bool shared, std::string& error);

    // --- whole geometries --------------------------------------------------
    // Replaces the current geometry with a reference feature, clipped to the
    // set extent (and to `land` when given, so coasts follow the game map).
    // geometry_source becomes modern_reference and the feature is cited.
    [[nodiscard]] bool adopt_reference(const ReferenceLayer& layer, const ReferenceFeature& feature,
                                       const geo::MultiPolygon* land, std::string& error);
    [[nodiscard]] bool add_part(const geo::Ring& ring, std::string& error);  // island or exclave
    [[nodiscard]] bool remove_part(std::size_t part, std::string& error);
    [[nodiscard]] bool create_province(const std::string& id, const std::string& name, const geo::Ring& ring,
                                       std::string& error);
    // Regenerates automatic drafts around the edited provinces (generate_drafts
    // with fill_around_protected: land a redrawn province no longer covers goes
    // to the nearest automatic draft).
    [[nodiscard]] bool regenerate_drafts(const geo::MultiPolygon& land, std::string& error);

    // --- history -----------------------------------------------------------
    [[nodiscard]] bool undo();
    [[nodiscard]] bool redo();
    [[nodiscard]] bool can_undo() const { return !undo_.empty(); }
    [[nodiscard]] bool can_redo() const { return !redo_.empty(); }
    [[nodiscard]] std::size_t unsaved_changes() const { return changes_; }
    [[nodiscard]] const std::string& last_step() const { return last_step_; }

    // --- checks, saving, reloading -----------------------------------------
    // Minimal checks that block a save: missing or duplicate ids, retired ids,
    // empty geometries, rings with fewer than 3 vertices, non-finite or
    // out-of-range coordinates, protected geometries changed. They do not
    // prove a geometry right (topology is checked by aeternum_provinces validate).
    [[nodiscard]] std::vector<Message> check() const;
    [[nodiscard]] SaveResult save(const std::string& note);
    // Discards unsaved changes and reads the file again.
    [[nodiscard]] bool reload(std::string& error);

private:
    struct Snapshot {
        std::vector<provinces::Province> provinces;
        std::string current;
        std::string label;
    };
    struct Drag {
        std::vector<std::pair<std::string, VertexRef>> targets;  // province id + vertex
    };
    [[nodiscard]] provinces::Province* edited();
    void push(const std::string& label);
    void touched(provinces::Province& p);
    [[nodiscard]] std::vector<std::pair<std::string, VertexRef>> coincident(geo::LonLat at) const;
    [[nodiscard]] bool editable(const provinces::Province& p, std::string& error) const;

    provinces::Dataset dataset_;
    std::vector<provinces::Province> saved_;  // as on disk, to detect protected changes
    std::string author_;
    std::string today_;
    std::string current_;
    std::optional<VertexRef> selected_;
    std::optional<Drag> drag_;
    std::vector<std::string> unlocked_;
    std::vector<Snapshot> undo_, redo_;
    std::size_t changes_ = 0;
    std::string last_step_;
};

// Backups of a set (newest first) and restoring one: the current file is
// backed up again before it is replaced, so a restore can be undone too.
[[nodiscard]] std::vector<std::filesystem::path> list_backups(const provinces::Dataset& dataset);
[[nodiscard]] std::filesystem::path backup_file(const provinces::Dataset& dataset, std::string& error);
[[nodiscard]] bool restore_backup(const provinces::Dataset& dataset, const std::filesystem::path& backup, std::string& error);

}  // namespace aeternum::editor

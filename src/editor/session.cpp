#include "editor/session.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <fstream>
#include <set>
#include <sstream>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"
#include "provinces/generate.hpp"
#include "provinces/io.hpp"
#include "provinces/report.hpp"

namespace aeternum::editor {

using provinces::Province;
using sources::ReviewStatus;

namespace {

constexpr const char* kTool = "aeternum editor";

geo::Ring* ring_of(Province& p, VertexRef v) {
    if (v.part >= p.geometry.size()) return nullptr;
    geo::Polygon& polygon = p.geometry[v.part];
    if (v.ring == 0) return &polygon.outer;
    return v.ring - 1 < polygon.holes.size() ? &polygon.holes[v.ring - 1] : nullptr;
}

const geo::Ring* ring_of(const Province& p, VertexRef v) { return ring_of(const_cast<Province&>(p), v); }

std::size_t ring_count(const geo::Polygon& polygon) { return 1 + polygon.holes.size(); }

const geo::Ring& ring_at(const geo::Polygon& polygon, std::size_t r) { return r == 0 ? polygon.outer : polygon.holes[r - 1]; }

double segment_distance(geo::LonLat p, geo::LonLat a, geo::LonLat b, geo::LonLat& closest) {
    const double dx = b.lon - a.lon, dy = b.lat - a.lat;
    const double len2 = dx * dx + dy * dy;
    double t = len2 > 0 ? ((p.lon - a.lon) * dx + (p.lat - a.lat) * dy) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    closest = {a.lon + t * dx, a.lat + t * dy};
    return std::hypot(p.lon - closest.lon, p.lat - closest.lat);
}

bool same_geometry(const geo::MultiPolygon& a, const geo::MultiPolygon& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t k = 0; k < a.size(); ++k) {
        if (a[k].outer != b[k].outer || a[k].holes != b[k].holes) return false;
    }
    return true;
}

bool finite_in_range(geo::LonLat p) {
    return std::isfinite(p.lon) && std::isfinite(p.lat) && p.lon >= -180.0 && p.lon <= 180.0 && p.lat >= -90.0 &&
           p.lat <= 90.0;
}

std::string utc_stamp() {
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &now);
#else
    gmtime_r(&now, &tm);
#endif
    char buffer[32];
    std::strftime(buffer, sizeof buffer, "%Y%m%d-%H%M%S", &tm);
    return buffer;
}

}  // namespace

EditSession::EditSession(provinces::Dataset dataset, std::string author, std::string today)
    : dataset_(std::move(dataset)), saved_(dataset_.provinces), author_(std::move(author)), today_(std::move(today)) {}

const Province* EditSession::current() const { return current_.empty() ? nullptr : dataset_.find(current_); }

Province* EditSession::edited() { return current_.empty() ? nullptr : dataset_.find(current_); }

void EditSession::unlock(const std::string& id) {
    if (!is_unlocked(id)) unlocked_.push_back(id);
}

bool EditSession::is_unlocked(const std::string& id) const {
    return std::find(unlocked_.begin(), unlocked_.end(), id) != unlocked_.end();
}

bool EditSession::editable(const Province& p, std::string& error) const {
    if (p.boundary_status == ReviewStatus::Verified && !is_unlocked(p.id)) {
        error = "'" + p.id + "' is verified: unlock it explicitly first (the save returns it to needs_revision)";
        return false;
    }
    return true;
}

bool EditSession::begin(const std::string& id, std::string& error) {
    const Province* p = dataset_.find(id);
    if (p == nullptr) {
        error = "no province '" + id + "' in set '" + dataset_.set.id + "'";
        return false;
    }
    if (!editable(*p, error)) return false;
    current_ = id;
    selected_.reset();
    return true;
}

void EditSession::push(const std::string& label) {
    undo_.push_back(Snapshot{dataset_.provinces, current_, label});
    redo_.clear();
    ++changes_;
    last_step_ = label;
}

void EditSession::touched(Province& p) {
    p.raw_geometry = provinces::closed_rings(p.geometry);
    p.geometry_type = "MultiPolygon";
}

std::optional<VertexRef> EditSession::pick_vertex(geo::LonLat point, double tolerance) const {
    const Province* p = current();
    if (p == nullptr) return std::nullopt;
    std::optional<VertexRef> best;
    double best_d = tolerance;
    for (std::size_t k = 0; k < p->geometry.size(); ++k) {
        for (std::size_t r = 0; r < ring_count(p->geometry[k]); ++r) {
            const geo::Ring& ring = ring_at(p->geometry[k], r);
            for (std::size_t i = 0; i < ring.size(); ++i) {
                const double d = std::hypot(ring[i].lon - point.lon, ring[i].lat - point.lat);
                if (d <= best_d) {
                    best_d = d;
                    best = VertexRef{k, r, i};
                }
            }
        }
    }
    return best;
}

std::optional<geo::LonLat> EditSession::vertex_position(VertexRef v) const {
    const Province* p = current();
    if (p == nullptr) return std::nullopt;
    const geo::Ring* ring = ring_of(*p, v);
    if (ring == nullptr || v.index >= ring->size()) return std::nullopt;
    return (*ring)[v.index];
}

std::vector<std::pair<std::string, VertexRef>> EditSession::coincident(geo::LonLat at) const {
    std::vector<std::pair<std::string, VertexRef>> out;
    for (const Province& p : dataset_.provinces) {
        for (std::size_t k = 0; k < p.geometry.size(); ++k) {
            for (std::size_t r = 0; r < ring_count(p.geometry[k]); ++r) {
                const geo::Ring& ring = ring_at(p.geometry[k], r);
                for (std::size_t i = 0; i < ring.size(); ++i) {
                    if (ring[i] == at) out.push_back({p.id, VertexRef{k, r, i}});
                }
            }
        }
    }
    return out;
}

bool EditSession::begin_drag(VertexRef vertex, bool shared, std::string& error) {
    const auto at = vertex_position(vertex);
    if (!at) {
        error = "no such vertex";
        return false;
    }
    Drag drag;
    drag.targets = shared ? coincident(*at) : std::vector<std::pair<std::string, VertexRef>>{{current_, vertex}};
    for (const auto& [id, v] : drag.targets) {
        if (!editable(*dataset_.find(id), error)) {
            error += " (shared vertex: hold Alt to move only this province)";
            return false;
        }
    }
    push(drag.targets.size() > 1 ? "move shared vertex (" + std::to_string(drag.targets.size()) + " provinces)" : "move vertex");
    drag_ = std::move(drag);
    selected_ = vertex;
    return true;
}

void EditSession::drag_to(geo::LonLat point) {
    if (!drag_ || !finite_in_range(point)) return;
    for (const auto& [id, v] : drag_->targets) {
        Province* p = dataset_.find(id);
        if (geo::Ring* ring = ring_of(*p, v); ring != nullptr && v.index < ring->size()) {
            (*ring)[v.index] = point;
            touched(*p);
        }
    }
}

void EditSession::end_drag() {
    if (!drag_) return;
    drag_.reset();
    // A click without movement is not a change.
    if (!undo_.empty() && undo_.back().provinces.size() == dataset_.provinces.size()) {
        bool same = true;
        for (std::size_t i = 0; same && i < dataset_.provinces.size(); ++i) {
            same = same_geometry(undo_.back().provinces[i].geometry, dataset_.provinces[i].geometry);
        }
        if (same) {
            undo_.pop_back();
            --changes_;
        }
    }
}

bool EditSession::move_vertex(VertexRef vertex, geo::LonLat to, bool shared, std::string& error) {
    if (!finite_in_range(to)) {
        error = "coordinates out of range or not finite";
        return false;
    }
    if (!begin_drag(vertex, shared, error)) return false;
    drag_to(to);
    end_drag();
    return true;
}

std::optional<VertexRef> EditSession::insert_vertex(geo::LonLat point, double tolerance, bool shared, std::string& error) {
    Province* p = edited();
    if (p == nullptr) {
        error = "no province selected for editing";
        return std::nullopt;
    }
    std::optional<VertexRef> after;
    geo::LonLat at{};
    double best = tolerance;
    for (std::size_t k = 0; k < p->geometry.size(); ++k) {
        for (std::size_t r = 0; r < ring_count(p->geometry[k]); ++r) {
            const geo::Ring& ring = ring_at(p->geometry[k], r);
            for (std::size_t i = 0; i < ring.size(); ++i) {
                geo::LonLat c{};
                const double d = segment_distance(point, ring[i], ring[(i + 1) % ring.size()], c);
                if (d <= best) {
                    best = d;
                    after = VertexRef{k, r, i};
                    at = c;
                }
            }
        }
    }
    if (!after) {
        error = "no edge of the province near the cursor";
        return std::nullopt;
    }
    const geo::Ring& ring = *ring_of(*p, *after);
    const geo::LonLat a = ring[after->index], b = ring[(after->index + 1) % ring.size()];
    if (at == a || at == b) {
        error = "a vertex is already there";
        return std::nullopt;
    }
    // Neighbours sharing the same edge get the same vertex.
    std::vector<std::pair<std::string, VertexRef>> others;
    if (shared) {
        for (const Province& q : dataset_.provinces) {
            if (q.id == p->id) continue;
            for (std::size_t k = 0; k < q.geometry.size(); ++k) {
                for (std::size_t r = 0; r < ring_count(q.geometry[k]); ++r) {
                    const geo::Ring& qr = ring_at(q.geometry[k], r);
                    for (std::size_t i = 0; i < qr.size(); ++i) {
                        const geo::LonLat u = qr[i], w = qr[(i + 1) % qr.size()];
                        if ((u == a && w == b) || (u == b && w == a)) others.push_back({q.id, VertexRef{k, r, i}});
                    }
                }
            }
        }
        for (const auto& [id, v] : others) {
            if (!editable(*dataset_.find(id), error)) return std::nullopt;
        }
    }
    push(others.empty() ? "insert vertex" : "insert shared vertex");
    p = edited();
    geo::Ring& target = *ring_of(*p, *after);
    target.insert(target.begin() + static_cast<std::ptrdiff_t>(after->index + 1), at);
    touched(*p);
    for (const auto& [id, v] : others) {
        Province* q = dataset_.find(id);
        geo::Ring& qr = *ring_of(*q, v);
        qr.insert(qr.begin() + static_cast<std::ptrdiff_t>(v.index + 1), at);
        touched(*q);
    }
    const VertexRef inserted{after->part, after->ring, after->index + 1};
    selected_ = inserted;
    return inserted;
}

bool EditSession::delete_vertex(VertexRef vertex, bool shared, std::string& error) {
    const auto at = vertex_position(vertex);
    if (!at) {
        error = "no such vertex";
        return false;
    }
    auto targets = shared ? coincident(*at) : std::vector<std::pair<std::string, VertexRef>>{{current_, vertex}};
    for (const auto& [id, v] : targets) {
        const Province& q = *dataset_.find(id);
        if (!editable(q, error)) return false;
        if (ring_of(q, v)->size() <= 3) {
            error = "a ring needs at least 3 vertices" + std::string(id == current_ ? "" : " (in '" + id + "')") +
                    ": remove the whole part instead";
            return false;
        }
    }
    push(targets.size() > 1 ? "delete shared vertex" : "delete vertex");
    // Erase from the highest index down so earlier references stay valid.
    std::sort(targets.begin(), targets.end(), [](const auto& x, const auto& y) { return x.second.index > y.second.index; });
    for (const auto& [id, v] : targets) {
        Province* q = dataset_.find(id);
        geo::Ring& ring = *ring_of(*q, v);
        ring.erase(ring.begin() + static_cast<std::ptrdiff_t>(v.index));
        touched(*q);
    }
    selected_.reset();
    return true;
}

bool EditSession::adopt_reference(const ReferenceLayer& layer, const ReferenceFeature& feature, const geo::MultiPolygon* land,
                                  std::string& error) {
    Province* p = edited();
    if (p == nullptr) {
        error = "no province selected for editing";
        return false;
    }
    if (!editable(*p, error)) return false;
    geo::MultiPolygon shape = geo::clip_intersection(feature.geometry, dataset_.set.extent);
    if (land != nullptr && p->kind == provinces::ProvinceKind::Land) {
        const geo::Bounds box = geo::bounds_of(shape).expanded(0.1);
        geo::MultiPolygon near;
        for (const geo::Polygon& polygon : *land) {
            if (geo::bounds_of(polygon).intersects(box)) near.push_back(polygon);
        }
        shape = geo::clip_intersection(shape, near);
    }
    if (shape.empty()) {
        error = "the reference feature does not overlap the set extent (or the land)";
        return false;
    }
    push("adopt reference " + layer.name + " " + feature.id);
    p = edited();
    p->geometry = std::move(shape);
    touched(*p);
    p->geometry_source = provinces::GeometrySource::ModernReference;
    if (p->generation_method == provinces::GenerationMethod::Automatic) p->generation_method = provinces::GenerationMethod::Manual;
    p->source_refs.push_back(sources::Citation{layer.source, layer.dataset + "/" + layer.name + ": " + feature.id + " " + feature.name,
                                               "ref_id=" + feature.id, today_, layer.dataset_version});
    const std::string note = "Geometry copied from the modern reference " + layer.dataset + "/" + layer.name + " '" +
                             feature.name + "' (ref_id " + feature.id + "), clipped to the set extent" +
                             (land != nullptr ? " and to the Natural Earth land" : "") +
                             ". Modern boundary: not a 1444 border until a historical source confirms it.";
    p->notes = p->notes.empty() ? note : p->notes + "\n" + note;
    return true;
}

bool EditSession::add_part(const geo::Ring& input, std::string& error) {
    Province* p = edited();
    if (p == nullptr) {
        error = "no province selected for editing";
        return false;
    }
    if (!editable(*p, error)) return false;
    geo::Ring ring = input;
    if (ring.size() >= 2 && ring.front() == ring.back()) ring.pop_back();
    if (ring.size() < 3) {
        error = "a part needs at least 3 vertices";
        return false;
    }
    for (const geo::LonLat& v : ring) {
        if (!finite_in_range(v)) {
            error = "coordinates out of range or not finite";
            return false;
        }
    }
    if (geo::signed_area_deg2(ring) < 0) std::reverse(ring.begin(), ring.end());  // outer rings counter-clockwise
    push("add part");
    p = edited();
    p->geometry.push_back(geo::Polygon{ring, {}});
    touched(*p);
    return true;
}

bool EditSession::remove_part(std::size_t part, std::string& error) {
    Province* p = edited();
    if (p == nullptr || part >= p->geometry.size()) {
        error = "no such part";
        return false;
    }
    if (!editable(*p, error)) return false;
    if (p->geometry.size() == 1) {
        error = "the only part of a province cannot be removed (retire the province instead)";
        return false;
    }
    push("remove part");
    p = edited();
    p->geometry.erase(p->geometry.begin() + static_cast<std::ptrdiff_t>(part));
    touched(*p);
    selected_.reset();
    return true;
}

bool EditSession::create_province(const std::string& id, const std::string& name, const geo::Ring& input, std::string& error) {
    if (!provinces::is_valid_province_id(id)) {
        error = "id '" + id + "' must be lowercase snake_case (letters, digits, _), starting with a letter";
        return false;
    }
    if (dataset_.find(id) != nullptr) {
        error = "id '" + id + "' already exists";
        return false;
    }
    if (dataset_.find_retired(id) != nullptr) {
        error = "id '" + id + "' was retired and can never be reused";
        return false;
    }
    if (name.empty()) {
        error = "a name is required";
        return false;
    }
    geo::Ring ring = input;
    if (ring.size() >= 2 && ring.front() == ring.back()) ring.pop_back();
    if (ring.size() < 3) {
        error = "a province needs at least 3 vertices";
        return false;
    }
    for (const geo::LonLat& v : ring) {
        if (!finite_in_range(v)) {
            error = "coordinates out of range or not finite";
            return false;
        }
    }
    if (geo::signed_area_deg2(ring) < 0) std::reverse(ring.begin(), ring.end());
    push("create province " + id);
    Province p;
    p.id = id;
    p.name = name;
    p.continent_id = dataset_.set.continent_id;
    p.boundary_status = ReviewStatus::Draft;
    p.generation_method = provinces::GenerationMethod::Manual;
    p.geometry_source = provinces::GeometrySource::GameplayApproximation;
    p.notes = "Drawn in the AETERNUM editor by " + author_ + ". Proposal: no source recorded yet.";
    p.geometry = {geo::Polygon{ring, {}}};
    touched(p);
    dataset_.provinces.push_back(std::move(p));
    current_ = id;
    selected_.reset();
    return true;
}

bool EditSession::regenerate_drafts(const geo::MultiPolygon& land, std::string& error) {
    if (dataset_.set.generation_method != "voronoi_land") {
        error = "set '" + dataset_.set.id + "' is built from administrative units: regenerate it with aeternum_provinces generate";
        return false;
    }
    provinces::GenerateOptions options;
    options.today = today_;
    options.note = "draft regenerated around manual edits by " + author_ + " (editor): land left by protected provinces assigned to the nearest draft seed";
    options.fill_around_protected = true;
    provinces::GenerateResult result = provinces::generate_drafts(dataset_, land, options);
    for (const provinces::Issue& i : result.report.issues()) {
        if (i.level == provinces::Level::Error) {
            error = i.code + " " + i.province + ": " + i.message;
            return false;
        }
    }
    push("regenerate automatic drafts (" + std::to_string(result.updated.size()) + " updated)");
    dataset_.provinces = std::move(result.dataset.provinces);
    return true;
}

bool EditSession::undo() {
    if (undo_.empty() || drag_) return false;
    redo_.push_back(Snapshot{dataset_.provinces, current_, undo_.back().label});
    dataset_.provinces = std::move(undo_.back().provinces);
    current_ = undo_.back().current;
    last_step_ = "undo: " + undo_.back().label;
    undo_.pop_back();
    if (changes_ > 0) --changes_;
    selected_.reset();
    if (!current_.empty() && dataset_.find(current_) == nullptr) current_.clear();
    return true;
}

bool EditSession::redo() {
    if (redo_.empty() || drag_) return false;
    undo_.push_back(Snapshot{dataset_.provinces, current_, redo_.back().label});
    dataset_.provinces = std::move(redo_.back().provinces);
    current_ = redo_.back().current;
    last_step_ = "redo: " + redo_.back().label;
    redo_.pop_back();
    ++changes_;
    selected_.reset();
    return true;
}

std::vector<Message> EditSession::check() const {
    std::vector<Message> out;
    auto error = [&](const std::string& text) { out.push_back({Severity::Error, text}); };
    std::set<std::string> ids;
    for (const Province& p : dataset_.provinces) {
        if (p.id.empty()) error("a province has no id");
        else if (!provinces::is_valid_province_id(p.id)) error("'" + p.id + "': id must be lowercase snake_case");
        if (!ids.insert(p.id).second) error("'" + p.id + "': duplicate id");
        if (dataset_.find_retired(p.id) != nullptr) error("'" + p.id + "': retired id reused");
        if (p.geometry.empty()) error("'" + p.id + "': empty geometry");
        for (std::size_t k = 0; k < p.geometry.size(); ++k) {
            for (std::size_t r = 0; r < ring_count(p.geometry[k]); ++r) {
                const geo::Ring& ring = ring_at(p.geometry[k], r);
                const std::string where = "'" + p.id + "' part " + std::to_string(k) + " ring " + std::to_string(r);
                if (ring.size() < 3) error(where + ": fewer than 3 vertices");
                for (std::size_t i = 0; i < ring.size(); ++i) {
                    if (!finite_in_range(ring[i])) {
                        error(where + " vertex " + std::to_string(i) + ": coordinates not finite or out of range");
                        break;
                    }
                }
            }
        }
        // Protected: a verified geometry changed without the explicit unlock.
        const auto saved = std::find_if(saved_.begin(), saved_.end(), [&](const Province& s) { return s.id == p.id; });
        if (saved != saved_.end() && saved->boundary_status == ReviewStatus::Verified && !same_geometry(saved->geometry, p.geometry) &&
            !is_unlocked(p.id)) {
            error("'" + p.id + "' is verified and was changed without unlocking it");
        }
    }
    for (const Province& s : saved_) {
        if (s.boundary_status == ReviewStatus::Verified && dataset_.find(s.id) == nullptr) {
            error("verified province '" + s.id + "' disappeared: retire it with aeternum_provinces retire");
        }
    }
    if (out.empty() && changes_ > 0) {
        out.push_back({Severity::Info, "minimal checks passed; run 'aeternum_provinces validate' for topology, coverage and sources"});
    }
    return out;
}

SaveResult EditSession::save(const std::string& note) {
    SaveResult result;
    if (author_.empty()) {
        result.message = "no author: start the editor with --author github:<user> (or person:<name>)";
        return result;
    }
    for (const Message& m : check()) {
        if (m.severity == Severity::Error) {
            result.message = "not saved: " + m.text;
            return result;
        }
    }
    provinces::Dataset copy = dataset_;
    const std::string text = note.empty() ? "edited in the AETERNUM editor" : note;
    if (std::string error = provinces::record_edits(copy, author_, text, today_, result.edited); !error.empty()) {
        result.message = "not saved: " + error;
        return result;
    }
    const bool regenerated_only = std::any_of(copy.provinces.begin(), copy.provinces.end(), [&](const Province& p) {
        const auto s = std::find_if(saved_.begin(), saved_.end(), [&](const Province& q) { return q.id == p.id; });
        return s != saved_.end() && s->revision.geometry_hash != p.revision.geometry_hash;
    });
    if (result.edited.empty() && copy.provinces.size() == saved_.size() && !regenerated_only) {
        result.ok = true;
        result.message = "nothing to save";
        return result;
    }
    for (const provinces::EditRecord& e : result.edited) {
        Province* p = copy.find(e.id);
        for (auto it = p->revision.history.rbegin(); it != p->revision.history.rend(); ++it) {
            if (it->action == provinces::HistoryAction::Edit) {
                it->tool = kTool;
                break;
            }
        }
    }
    std::string error;
    if (std::filesystem::exists(copy.provinces_file())) {
        result.backup = backup_file(copy, error);
        if (result.backup.empty()) {
            result.message = "not saved: " + error;
            return result;
        }
    }
    if (error = provinces::save_provinces(copy); !error.empty()) {
        result.message = "not saved: " + error + " (the file on disk is unchanged)";
        return result;
    }
    // Automatic drafts regenerated in the session carry their own history entry.
    std::size_t regenerated = 0;
    for (const Province& p : copy.provinces) {
        const auto before = std::find_if(saved_.begin(), saved_.end(), [&](const Province& s) { return s.id == p.id; });
        const bool edited = std::any_of(result.edited.begin(), result.edited.end(), [&](const auto& e) { return e.id == p.id; });
        if (!edited && before != saved_.end() && before->revision.geometry_hash != p.revision.geometry_hash) ++regenerated;
    }
    dataset_ = std::move(copy);
    saved_ = dataset_.provinces;
    undo_.clear();
    redo_.clear();
    changes_ = 0;
    result.ok = true;
    std::string ids;
    for (const provinces::EditRecord& e : result.edited) ids += (ids.empty() ? "" : ", ") + e.id + " (" + e.new_status + ")";
    result.message = "saved " + std::to_string(result.edited.size()) + " edited province(s): " + ids +
                     (regenerated > 0 ? "; " + std::to_string(regenerated) + " automatic draft(s) regenerated" : "") +
                     (result.backup.empty() ? "" : "; previous version: " + result.backup.filename().string());
    last_step_ = "save";
    return result;
}

bool EditSession::reload(std::string& error) {
    provinces::Report report;
    auto fresh = provinces::load_dataset(dataset_.dir, report);
    if (!fresh) {
        error = report.issues().empty() ? "cannot read " + dataset_.provinces_file().generic_string()
                                        : report.issues().front().message;
        return false;
    }
    dataset_ = std::move(*fresh);
    saved_ = dataset_.provinces;
    undo_.clear();
    redo_.clear();
    changes_ = 0;
    selected_.reset();
    drag_.reset();
    if (!current_.empty() && dataset_.find(current_) == nullptr) current_.clear();
    last_step_ = "reload";
    return true;
}

std::vector<std::filesystem::path> list_backups(const provinces::Dataset& dataset) {
    std::vector<std::filesystem::path> out;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dataset.dir / "backups", ec)) {
        if (entry.path().extension() == ".bak") out.push_back(entry.path());
    }
    std::sort(out.rbegin(), out.rend());
    return out;
}

std::filesystem::path backup_file(const provinces::Dataset& dataset, std::string& error) {
    const std::filesystem::path dir = dataset.dir / "backups";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const std::string stem = "provinces-" + utc_stamp();
    std::filesystem::path target = dir / (stem + ".geojson.bak");
    for (int n = 2; std::filesystem::exists(target); ++n) target = dir / (stem + "-" + std::to_string(n) + ".geojson.bak");
    std::filesystem::copy_file(dataset.provinces_file(), target, ec);
    if (ec) {
        error = "cannot back up " + dataset.provinces_file().generic_string() + ": " + ec.message();
        return {};
    }
    return target;
}

bool restore_backup(const provinces::Dataset& dataset, const std::filesystem::path& backup, std::string& error) {
    std::ifstream in(backup, std::ios::binary);
    if (!in) {
        error = "cannot open " + backup.generic_string();
        return false;
    }
    std::ostringstream text;
    text << in.rdbuf();
    provinces::Report report;
    if (!provinces::parse_provinces(text.str(), backup.generic_string(), dataset.set.id, report) || report.has_errors()) {
        error = backup.generic_string() + " is not a readable province file for set '" + dataset.set.id + "'" +
                (report.issues().empty() ? "" : ": " + report.issues().front().message);
        return false;
    }
    if (std::filesystem::exists(dataset.provinces_file()) && backup_file(dataset, error).empty()) return false;
    const std::filesystem::path temp = dataset.provinces_file().string() + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << text.str();
        if (!out) {
            error = "cannot write " + temp.generic_string();
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(temp, dataset.provinces_file(), ec);
    if (ec) {
        std::filesystem::remove(dataset.provinces_file(), ec);
        std::filesystem::rename(temp, dataset.provinces_file(), ec);
    }
    if (ec) {
        error = "cannot replace " + dataset.provinces_file().generic_string() + ": " + ec.message();
        return false;
    }
    return true;
}

}  // namespace aeternum::editor

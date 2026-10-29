// Province editor inside the game window (docs/editor.md). The editing logic
// lives in src/editor (tested without a window); this file maps mouse and
// keys to it, draws the editable geometry and the reference layer over the
// map, and reloads the map after a save.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <sstream>

#include "app/application.hpp"
#include "geo/geometry.hpp"
#include "geodata/geodata.hpp"
#include "importer/pipeline.hpp"
#include "map/text.hpp"
#include "provinces/io.hpp"
#include "provinces/provenance.hpp"
#include "provinces/topology.hpp"
#include "sim/journal.hpp"
#include "sources/parse.hpp"
#include "world/world_map_io.hpp"

namespace aeternum::app {

namespace {

constexpr render::Rgba kPanel{20, 24, 26, 215};
constexpr render::Rgba kText{236, 230, 214, 255};
constexpr render::Rgba kTextDim{176, 172, 160, 255};
constexpr render::Rgba kError{240, 120, 100, 255};
constexpr render::Rgba kWarning{240, 200, 110, 255};
constexpr render::Rgba kOk{150, 210, 140, 255};
constexpr render::Rgba kEdited{150, 24, 24, 255};       // outline of the province being edited
constexpr render::Rgba kOthers{60, 56, 50, 170};        // live outlines of the other provinces of the set
constexpr render::Rgba kReference{132, 64, 150, 200};   // reference layer
constexpr render::Rgba kReferenceHot{176, 52, 196, 255};
constexpr render::Rgba kDrawing{30, 90, 190, 255};
constexpr render::Rgba kVertex{250, 248, 240, 255};
constexpr render::Rgba kVertexEdge{40, 20, 20, 255};
constexpr render::Rgba kSelected{255, 214, 40, 255};

std::string today_utc() {
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &now);
#else
    gmtime_r(&now, &tm);
#endif
    char buffer[16];
    std::strftime(buffer, sizeof buffer, "%Y-%m-%d", &tm);
    return buffer;
}

std::vector<std::string> fold_lines(const std::vector<std::string>& lines) {
    std::vector<std::string> out;
    for (const std::string& l : lines) out.push_back(map::ascii_fold(l));
    return out;
}

std::size_t vertex_count(const geo::MultiPolygon& g) {
    std::size_t n = 0;
    for (const geo::Polygon& p : g) {
        n += p.outer.size();
        for (const geo::Ring& h : p.holes) n += h.size();
    }
    return n;
}

}  // namespace

// --- helpers -------------------------------------------------------------------

geo::Vec2 Application::to_screen(geo::LonLat point) const { return camera_->world_to_screen(projection_->forward(point)); }

double Application::pixel_tolerance(double pixels) const {
    const geo::Vec2 a = camera_->screen_to_world({0.0, 0.0});
    const geo::Vec2 b = camera_->screen_to_world({0.0, pixels * pixel_scale_});
    return std::abs(projection_->inverse(a).lat - projection_->inverse(b).lat);
}

const editor::ReferenceLayer* Application::shown_reference() const {
    if (reference_index_ < 0 || static_cast<std::size_t>(reference_index_) >= references_.size()) return nullptr;
    return &references_[static_cast<std::size_t>(reference_index_)];
}

geo::LonLat Application::snapped(geo::LonLat point) const {
    if (!snap_) return point;
    const double tolerance = pixel_tolerance(8.0);
    std::optional<geo::LonLat> best;
    double best_d = tolerance;
    // Vertices of the other provinces first: shared borders should coincide exactly.
    if (editor_) {
        for (const provinces::Province& p : editor_->dataset().provinces) {
            if (p.id == editor_->current_id()) continue;
            if (!geo::bounds_of(p.geometry).expanded(tolerance).contains(point)) continue;
            for (const geo::Polygon& polygon : p.geometry) {
                for (std::size_t r = 0; r <= polygon.holes.size(); ++r) {
                    for (const geo::LonLat& v : r == 0 ? polygon.outer : polygon.holes[r - 1]) {
                        const double d = std::hypot(v.lon - point.lon, v.lat - point.lat);
                        if (d < best_d) {
                            best_d = d;
                            best = v;
                        }
                    }
                }
            }
        }
    }
    if (best) return *best;
    if (const editor::ReferenceLayer* layer = shown_reference()) {
        if (auto v = layer->nearest_vertex(point, tolerance)) return *v;
    }
    return point;
}

void Application::editor_message(editor::Severity severity, const std::string& text) {
    editor_log_.push_back({severity, text});
    if (editor_log_.size() > 6) editor_log_.erase(editor_log_.begin());
    std::cout << (severity == editor::Severity::Error ? "editor error: " : "editor: ") << text << "\n";
}

void Application::ask(const std::string& label, std::function<void(const std::string&)> done) {
    prompt_label_ = label;
    prompt_text_.clear();
    prompt_done_ = std::move(done);
    SDL_StartTextInput(window_);
}

const geo::MultiPolygon* Application::land() {
    if (!land_ && editor_) {
        geodata::Paths paths{options_.root};
        geo::Bounds box = geo::bounds_of(editor_->dataset().set.extent).expanded(1.0);
        geo::IssueLog log;
        land_ = geodata::load_fine_land(paths, log, &box);
        if (!land_) editor_message(editor::Severity::Error, "Natural Earth land not available: run scripts/fetch_natural_earth");
    }
    return land_ ? &*land_ : nullptr;
}

void Application::show_reference(const std::string& name) {
    if (name == "none" || name.empty()) {
        reference_index_ = -1;
        return;
    }
    for (std::size_t i = 0; i < references_.size(); ++i) {
        if (references_[i].name == name) {
            reference_index_ = static_cast<int>(i);
            return;
        }
    }
    editor_message(editor::Severity::Warning, "reference layer '" + name + "' not found (run scripts/fetch_istat)");
}

void Application::cycle_reference() {
    if (references_.empty()) {
        editor_message(editor::Severity::Warning, "no reference layers: run scripts/fetch_istat");
        return;
    }
    reference_index_ = reference_index_ + 1 >= static_cast<int>(references_.size()) ? -1 : reference_index_ + 1;
    const editor::ReferenceLayer* layer = shown_reference();
    editor_message(editor::Severity::Info, layer ? "reference: " + layer->dataset + "/" + layer->name : "reference: none");
}

// --- start / stop ---------------------------------------------------------------

bool Application::start_editor(const std::string& province_id) {
    std::string error;
    if (editor_ && editor_->dataset().find(province_id) != nullptr) {
        if (!editor_->begin(province_id, error)) {
            editor_message(editor::Severity::Error, error + " (U: unlock)");
            return false;
        }
        editor_message(editor::Severity::Info, "editing " + province_id);
        return true;
    }
    if (editor_ && editor_->unsaved_changes() > 0) {
        editor_message(editor::Severity::Error, "save or discard the changes in set " + editor_->dataset().set.id + " first");
        return false;
    }
    // Every set is read: a world extent ("all the world except ...") depends on the others.
    std::optional<provinces::Dataset> found;
    {
        std::vector<provinces::Dataset> all;
        provinces::Report report;
        for (const auto& dir : provinces::dataset_dirs(options_.root / "data/world/provinces")) {
            if (auto d = provinces::load_dataset(dir, report)) all.push_back(std::move(*d));
        }
        provinces::resolve_extents(all, report);
        editor_others_.clear();
        for (provinces::Dataset& d : all) {
            if (!found && d.find(province_id) != nullptr) found = std::move(d);
            else editor_others_.push_back(std::move(d));
        }
    }
    if (!found) {
        editor_message(editor::Severity::Error, "no official province '" + province_id + "' in data/world/provinces");
        return false;
    }
    if (found->file_schema != provinces::kProvincesSchema) {
        editor_message(editor::Severity::Error, "set " + found->set.id + " uses an older schema: run aeternum_provinces migrate");
        return false;
    }
    land_.reset();
    editor_ = std::make_unique<editor::EditSession>(std::move(*found), options_.author, today_utc());
    if (!registry_) {
        geo::IssueLog log;
        registry_ = sources::load_registry(options_.root / "data/sources/registry.json", log);
    }
    if (!references_loaded_) {
        references_loaded_ = true;
        const auto started = std::chrono::steady_clock::now();
        for (const auto& path : editor::reference_files(options_.root)) {
            if (auto layer = editor::load_reference(path, error)) {
                references_.push_back(std::move(*layer));
            } else {
                editor_message(editor::Severity::Warning, error);
            }
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        std::cout << "editor: " << references_.size() << " reference layers loaded in " << seconds << " s\n";
        if (!options_.reference_layer.empty()) show_reference(options_.reference_layer);
    }
    if (!editor_->begin(province_id, error)) {
        editor_message(editor::Severity::Error, error + " (U: unlock)");
        return true;  // the session is open; the province stays locked
    }
    if (options_.author.empty()) {
        editor_message(editor::Severity::Warning, "no --author: edits can be made but not saved");
    }
    editor_message(editor::Severity::Info, "editing " + province_id + " in set " + editor_->dataset().set.id);
    return true;
}

void Application::stop_editor(bool force) {
    if (!editor_) return;
    if (editor_->unsaved_changes() > 0 && !force) {
        confirm_discard_ = true;
        editor_message(editor::Severity::Warning,
                       std::to_string(editor_->unsaved_changes()) + " unsaved change(s): Ctrl+S saves, Esc again discards");
        return;
    }
    if (editor_->unsaved_changes() > 0) {
        std::string error;
        if (!editor_->reload(error)) editor_message(editor::Severity::Error, error);
        editor_message(editor::Severity::Warning, "changes discarded");
    }
    confirm_discard_ = false;
    drawing_active_ = false;
    drawing_.clear();
    editor_->end();
}

// Incremental validation (docs/topology.md): the province being edited and
// its neighbours, with the unsaved edits, against every other set. Only
// reports; nothing is changed.
void Application::editor_validate() {
    const std::string id = editor_->current_id();
    if (id.empty()) {
        editor_message(editor::Severity::Warning, "no province selected for validation");
        return;
    }
    const auto started = std::chrono::steady_clock::now();
    std::vector<provinces::Dataset> sets = editor_others_;
    sets.push_back(editor_->dataset());
    provinces::Report report;
    (void)provinces::check_listed_integrity(sets, {id}, report);
    provinces::TopologyOptions options;
    options.only = {id};
    const provinces::TopologyResult result = provinces::check_topology(sets, options, report);
    report.sort();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    const std::size_t errors = report.count(provinces::Level::Error), warnings = report.count(provinces::Level::Warning),
                      reviews = report.count(provinces::Level::Review);
    char head[160];
    std::snprintf(head, sizeof head, "validation of %s and neighbours (%zu pairs, %.0f ms): %zu errors, %zu warnings, %zu to review",
                  id.c_str(), result.pairs_checked, ms, errors, warnings, reviews);
    editor_message(errors > 0 ? editor::Severity::Error : warnings > 0 ? editor::Severity::Warning : editor::Severity::Info, head);
    std::size_t shown = 0;
    for (const provinces::Issue& issue : report.issues()) {
        if (shown == 3) break;
        if (issue.level == provinces::Level::Exception) continue;
        editor_message(issue.level == provinces::Level::Error ? editor::Severity::Error : editor::Severity::Warning,
                       issue.code + " " + issue.province + (issue.other.empty() ? "" : "/" + issue.other) + ": " + issue.message);
        ++shown;
    }
    std::cout << head << "\n";
    for (const provinces::Issue& issue : report.issues()) std::cout << "  " << issue.code << " " << issue.province << " " << issue.message << "\n";
}

void Application::editor_reload() {
    std::string error;
    if (editor_->reload(error)) {
        editor_message(editor::Severity::Info, "reloaded " + editor_->dataset().provinces_file().filename().string() + " from disk");
    } else {
        editor_message(editor::Severity::Error, "reload failed: " + error);
    }
}

void Application::editor_save(const std::string& note) {
    const editor::SaveResult result = editor_->save(note);
    editor_message(result.ok ? editor::Severity::Info : editor::Severity::Error, result.message);
    if (result.ok && !result.edited.empty()) reimport();
}

bool Application::reimport() {
    const auto started = std::chrono::steady_clock::now();
    std::ostringstream progress;
    importer::Paths paths{options_.root};
    importer::ImportResult result = importer::run_import(paths, progress);
    if (!result.map) {
        editor_message(editor::Severity::Error, "re-import failed: " +
                                                     (result.log.items().empty() ? std::string("see the import report")
                                                                                 : result.log.items().front().message));
        return false;
    }
    if (const std::string error = world::write_world_map(paths.output(), *result.map); !error.empty()) {
        editor_message(editor::Severity::Warning, "map not cached: " + error);
    }
    importer::write_report(paths.report(), result);
    // The renderer and the query point into the old map: rebuild them.
    renderer_.reset();
    query_.reset();
    world_ = std::move(result.map);
    renderer_ = std::make_unique<render::MapRenderer>();
    if (const std::string error = renderer_->upload(*world_, *projection_); !error.empty()) {
        fail(error);
        running_ = false;
        return false;
    }
    load_terrain();
    query_ = std::make_unique<game::MapQuery>(*world_);
    edges_ = game::shared_province_edges(*world_);
    // The land graph is shared with the running simulation: rebuilt in place, and every army
    // checks its route against it on the next day (docs/military.md).
    if (movement_graph_) *movement_graph_ = sim::MovementGraph::from_world(*world_);
    if (campaign_) {
        geo::IssueLog log;
        world::validate_campaign(*campaign_, *world_, log);
        if (log.has_errors()) {
            campaign_warning_ = "Campagna non valida dopo la modifica: " + log.items().front().message;
            reset_campaign();
        }
    }
    apply_mode(mode_);
    if (has_selection_) select_at(selection_point_);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    editor_message(editor::Severity::Info, "map re-imported in " + std::to_string(seconds).substr(0, 4) + " s");
    return true;
}

// --- input ---------------------------------------------------------------------------

bool Application::editor_handle(const SDL_Event& event) {
    // A text prompt takes every key until Enter or Esc.
    if (prompt_done_) {
        if (event.type == SDL_EVENT_TEXT_INPUT) {
            prompt_text_ += event.text.text;
            return true;
        }
        if (event.type == SDL_EVENT_KEY_DOWN) {
            if (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER) {
                auto done = std::move(prompt_done_);
                prompt_done_ = nullptr;
                SDL_StopTextInput(window_);
                done(prompt_text_);
            } else if (event.key.key == SDLK_ESCAPE) {
                prompt_done_ = nullptr;
                SDL_StopTextInput(window_);
                editor_message(editor::Severity::Info, "cancelled");
            } else if (event.key.key == SDLK_BACKSPACE && !prompt_text_.empty()) {
                // Drop one UTF-8 character.
                do prompt_text_.pop_back();
                while (!prompt_text_.empty() && (static_cast<unsigned char>(prompt_text_.back()) & 0xC0) == 0x80);
            }
            return true;
        }
        return event.type == SDL_EVENT_KEY_UP;
    }
    if (!editing()) return false;

    const SDL_Keymod mod = SDL_GetModState();
    const bool ctrl = (mod & SDL_KMOD_CTRL) != 0;
    const bool alt = (mod & SDL_KMOD_ALT) != 0;
    const bool shift = (mod & SDL_KMOD_SHIFT) != 0;
    std::string error;

    switch (event.type) {
        case SDL_EVENT_KEY_DOWN: {
            const SDL_Keycode key = event.key.key;
            if (ctrl && key == SDLK_Z && !shift) {
                if (!editor_->undo()) editor_message(editor::Severity::Warning, "nothing to undo");
                else editor_message(editor::Severity::Info, editor_->last_step());
                return true;
            }
            if (ctrl && (key == SDLK_Y || (key == SDLK_Z && shift))) {
                if (!editor_->redo()) editor_message(editor::Severity::Warning, "nothing to redo");
                else editor_message(editor::Severity::Info, editor_->last_step());
                return true;
            }
            if (ctrl && key == SDLK_S) {
                ask("Nota del salvataggio (cosa e perche'), Invio per salvare:", [this](const std::string& note) { editor_save(note); });
                return true;
            }
            if (ctrl && key == SDLK_R) {
                if (editor_->unsaved_changes() > 0 && !confirm_discard_) {
                    confirm_discard_ = true;
                    editor_message(editor::Severity::Warning, "Ctrl+R again discards the unsaved changes");
                } else {
                    confirm_discard_ = false;
                    editor_reload();
                }
                return true;
            }
            if (key == SDLK_ESCAPE) {
                if (drawing_active_) {
                    drawing_active_ = false;
                    drawing_.clear();
                    editor_message(editor::Severity::Info, "drawing cancelled");
                } else {
                    stop_editor(confirm_discard_);
                }
                return true;
            }
            if (key == SDLK_E && !ctrl) {
                stop_editor(confirm_discard_);
                return true;
            }
            if (key == SDLK_DELETE || key == SDLK_BACKSPACE) {
                if (drawing_active_) {
                    if (!drawing_.empty()) drawing_.pop_back();
                } else if (auto v = editor_->selected()) {
                    if (editor_->delete_vertex(*v, !alt, error)) editor_message(editor::Severity::Info, editor_->last_step());
                    else editor_message(editor::Severity::Error, error);
                } else {
                    editor_message(editor::Severity::Warning, "select a vertex first (click on it)");
                }
                return true;
            }
            if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && drawing_active_) {
                const std::vector<geo::LonLat> ring = drawing_;
                drawing_active_ = false;
                drawing_.clear();
                if (drawing_part_) {
                    if (editor_->add_part(ring, error)) editor_message(editor::Severity::Info, "part added");
                    else editor_message(editor::Severity::Error, error);
                } else {
                    ask("Id della nuova provincia (snake_case, stabile):", [this, ring](const std::string& id) {
                        ask("Nome della provincia " + id + ":", [this, ring, id](const std::string& name) {
                            std::string e;
                            if (editor_->create_province(id, name, ring, e)) {
                                editor_message(editor::Severity::Info, "created " + id + " (draft, gameplay_approximation)");
                            } else {
                                editor_message(editor::Severity::Error, e);
                            }
                        });
                    });
                }
                return true;
            }
            switch (key) {
                case SDLK_L: cycle_reference(); return true;
                case SDLK_V: editor_validate(); return true;
                case SDLK_Q:
                    snap_ = !snap_;
                    editor_message(editor::Severity::Info, snap_ ? "snapping on" : "snapping off");
                    return true;
                case SDLK_N:
                case SDLK_P:
                    drawing_active_ = true;
                    drawing_part_ = key == SDLK_P;
                    drawing_.clear();
                    editor_message(editor::Severity::Info, drawing_part_ ? "draw the new part: click the vertices, Enter to finish"
                                                                         : "draw the new province: click the vertices, Enter to finish");
                    return true;
                case SDLK_T: {
                    const editor::ReferenceLayer* layer = shown_reference();
                    const editor::ReferenceFeature* feature = layer ? layer->at(cursor_) : nullptr;
                    if (feature == nullptr) {
                        editor_message(editor::Severity::Warning, "no reference feature under the cursor (L shows a layer)");
                    } else if (editor_->adopt_reference(*layer, *feature, land(), error)) {
                        editor_message(editor::Severity::Info, "geometry from " + layer->name + " '" + feature->name +
                                                                   "' (modern reference); G regenerates the drafts around it");
                    } else {
                        editor_message(editor::Severity::Error, error);
                    }
                    return true;
                }
                case SDLK_G:
                    if (const geo::MultiPolygon* l = land()) {
                        if (editor_->regenerate_drafts(*l, error)) editor_message(editor::Severity::Info, editor_->last_step());
                        else editor_message(editor::Severity::Error, error);
                    }
                    return true;
                case SDLK_X: {
                    const provinces::Province* p = editor_->current();
                    for (std::size_t k = 0; p != nullptr && k < p->geometry.size(); ++k) {
                        if (geo::point_in_polygon(cursor_, p->geometry[k])) {
                            if (editor_->remove_part(k, error)) editor_message(editor::Severity::Info, "part removed");
                            else editor_message(editor::Severity::Error, error);
                            return true;
                        }
                    }
                    editor_message(editor::Severity::Warning, "put the cursor inside the part to remove");
                    return true;
                }
                case SDLK_U: {
                    const auto pick = query_->pick(cursor_);
                    std::string id = editor_->current_id();
                    if (pick.province) id = world_->provinces[*pick.province].id;
                    ask("Provincia verificata '" + id + "': digita SBLOCCA per modificarla (tornera' needs_revision)",
                        [this, id](const std::string& answer) {
                            if (answer != "SBLOCCA") {
                                editor_message(editor::Severity::Info, "not unlocked");
                                return;
                            }
                            editor_->unlock(id);
                            std::string e;
                            if (editor_->begin(id, e)) editor_message(editor::Severity::Warning, "unlocked " + id);
                            else editor_message(editor::Severity::Error, e);
                        });
                    return true;
                }
                default: return false;
            }
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            if (event.button.button != SDL_BUTTON_LEFT || drawing_active_) return false;
            const geo::LonLat at = to_lonlat(event.button.x, event.button.y);
            if (auto v = editor_->pick_vertex(at, pixel_tolerance(7.0))) {
                if (editor_->begin_drag(*v, !alt, error)) {
                    vertex_drag_ = true;
                } else {
                    editor_->select(v);
                    editor_message(editor::Severity::Error, error);
                }
                return true;
            }
            return false;  // the map pans as usual
        }
        case SDL_EVENT_MOUSE_MOTION:
            if (vertex_drag_) {
                cursor_ = to_lonlat(event.motion.x, event.motion.y);
                cursor_on_map_ = true;
                editor_->drag_to(snapped(cursor_));
                return true;
            }
            return false;
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            if (event.button.button != SDL_BUTTON_LEFT) return false;
            if (vertex_drag_) {
                vertex_drag_ = false;
                editor_->end_drag();
                editor_message(editor::Severity::Info, editor_->unsaved_changes() > 0 ? editor_->last_step() : "vertex selected");
                return true;
            }
            if (drag_moved_) return false;  // end of a pan
            dragging_ = false;
            const geo::LonLat at = to_lonlat(event.button.x, event.button.y);
            if (drawing_active_) {
                drawing_.push_back(snapped(at));
                return true;
            }
            if (ctrl) {
                if (editor_->insert_vertex(snapped(at), pixel_tolerance(7.0), !alt, error)) {
                    editor_message(editor::Severity::Info, editor_->last_step());
                } else {
                    editor_message(editor::Severity::Error, error);
                }
                return true;
            }
            // Plain click: select the province under the cursor and edit it.
            select_at(at);
            if (selection_.province) {
                const std::string& id = world_->provinces[*selection_.province].id;
                if (id != editor_->current_id()) start_editor(id);
            }
            editor_->select(std::nullopt);
            return true;
        }
        default:
            return false;
    }
}

// --- drawing ---------------------------------------------------------------------------

void Application::editor_draw_map() {
    if (!editing()) return;
    const float px = pixel_scale_;
    const double w = camera_->viewport_width(), h = camera_->viewport_height();
    geo::Bounds view;
    view.extend(projection_->inverse(camera_->screen_to_world({0, 0})));
    view.extend(projection_->inverse(camera_->screen_to_world({w, h})));
    auto visible = [&](const geo::Bounds& b) { return b.intersects(view); };

    auto draw_ring = [&](const geo::Ring& ring, float width, render::Rgba color, double min_step) {
        if (ring.size() < 2) return;
        geo::Vec2 first = to_screen(ring.front());
        geo::Vec2 last = first;
        for (std::size_t i = 1; i <= ring.size(); ++i) {
            const geo::Vec2 s = i == ring.size() ? first : to_screen(ring[i]);
            if (i < ring.size() && std::hypot(s.x - last.x, s.y - last.y) < min_step) continue;
            renderer_->overlay_line(static_cast<float>(last.x), static_cast<float>(last.y), static_cast<float>(s.x),
                                    static_cast<float>(s.y), width, color);
            last = s;
        }
    };
    auto draw_geometry = [&](const geo::MultiPolygon& g, float width, render::Rgba color, double min_step) {
        for (const geo::Polygon& p : g) {
            if (!visible(geo::bounds_of(p))) continue;
            draw_ring(p.outer, width, color, min_step);
            for (const geo::Ring& hole : p.holes) draw_ring(hole, width, color, min_step);
        }
    };

    if (const editor::ReferenceLayer* layer = shown_reference()) {
        const editor::ReferenceFeature* hot = layer->at(cursor_);
        for (const editor::ReferenceFeature& f : layer->features) {
            if (!visible(f.bounds) || &f == hot) continue;
            draw_geometry(f.geometry, 1.4f * px, kReference, 1.5 * px);
        }
        if (hot != nullptr) draw_geometry(hot->geometry, 2.6f * px, kReferenceHot, 1.0 * px);
    }
    // Live outlines of the whole set (the filled map shows the last import).
    for (const provinces::Province& p : editor_->dataset().provinces) {
        if (p.id != editor_->current_id()) draw_geometry(p.geometry, 1.2f * px, kOthers, 1.0 * px);
    }
    const provinces::Province* current = editor_->current();
    if (current != nullptr) {
        draw_geometry(current->geometry, 3.0f * px, kEdited, 0.0);
        if (vertex_count(current->geometry) <= 6000) {
            // Markers closer than ~2 marker widths on screen are skipped (zoom in
            // to reach them): a dense coast would otherwise hide the outline.
            const float size = 6.0f * px;
            for (const geo::Polygon& polygon : current->geometry) {
                if (!visible(geo::bounds_of(polygon))) continue;
                for (std::size_t r = 0; r <= polygon.holes.size(); ++r) {
                    geo::Vec2 last{-1e9, -1e9};
                    for (const geo::LonLat& v : r == 0 ? polygon.outer : polygon.holes[r - 1]) {
                        const geo::Vec2 s = to_screen(v);
                        if (std::hypot(s.x - last.x, s.y - last.y) < 2.2 * size) continue;
                        last = s;
                        const float x = static_cast<float>(s.x), y = static_cast<float>(s.y);
                        renderer_->overlay_rect(x - size * 0.5f - px, y - size * 0.5f - px, size + 2 * px, size + 2 * px, kVertexEdge);
                        renderer_->overlay_rect(x - size * 0.5f, y - size * 0.5f, size, size, kVertex);
                    }
                }
            }
        }
        if (auto v = editor_->selected()) {
            if (auto at = editor_->vertex_position(*v)) {
                const geo::Vec2 s = to_screen(*at);
                const float size = 11.0f * px;
                renderer_->overlay_rect(static_cast<float>(s.x) - size * 0.5f - px, static_cast<float>(s.y) - size * 0.5f - px,
                                        size + 2 * px, size + 2 * px, kVertexEdge);
                renderer_->overlay_rect(static_cast<float>(s.x) - size * 0.5f, static_cast<float>(s.y) - size * 0.5f, size, size,
                                        kSelected);
            }
        }
    }
    if (drawing_active_) {
        for (std::size_t i = 0; i < drawing_.size(); ++i) {
            const geo::Vec2 a = to_screen(drawing_[i]);
            const geo::Vec2 b = to_screen(i + 1 < drawing_.size() ? drawing_[i + 1] : cursor_);
            renderer_->overlay_line(static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(b.x),
                                    static_cast<float>(b.y), 2.0f * px, kDrawing);
            renderer_->overlay_rect(static_cast<float>(a.x) - 4 * px, static_cast<float>(a.y) - 4 * px, 8 * px, 8 * px, kDrawing);
        }
    }
}

void Application::editor_draw_hud(float s, float pad, float top) {
    const int w = camera_->viewport_width();
    const int h = camera_->viewport_height();
    if (editing()) {
        const provinces::Province* p = editor_->current();
        std::vector<std::string> lines;
        std::vector<render::Rgba> colors;
        auto add = [&](const std::string& text, render::Rgba color = kText) {
            lines.push_back(text);
            colors.push_back(color);
        };
        add("EDITOR DEI CONFINI - set " + editor_->dataset().set.id);
        if (p != nullptr) {
            add("Provincia: " + p->name + "  [" + p->id + "]  tipo " + std::string(provinces::to_string(p->kind)));
            const bool verified = p->boundary_status == sources::ReviewStatus::Verified;
            add("Stato: " + std::string(sources::to_string(p->boundary_status)) + "   metodo: " +
                    std::string(provinces::to_string(p->generation_method)) + "   geometria: " +
                    std::string(provinces::to_string(p->geometry_source)),
                verified ? kWarning : kText);
            if (p->geometry_source != provinces::GeometrySource::HistoricalReconstruction) {
                add("Non e' una ricostruzione storica verificata", kTextDim);
            }
            if (registry_) {
                const provinces::ProvinceProvenance view = provinces::provenance_of(*p, *registry_, nullptr);
                for (const provinces::GeometrySourceUse& g : view.geometry) {
                    std::string line = "Fonte: " + g.citation.source;
                    if (g.source != nullptr) {
                        line += " " + (g.citation.dataset_version.empty() ? g.source->dataset_version : g.citation.dataset_version) +
                                "  licenza " + std::string(sources::to_string(g.source->license.status)) + ", revisione " +
                                std::string(sources::to_string(g.source->review.status));
                    } else {
                        line += "  (non nel registro)";
                    }
                    add(line, g.source == nullptr ? kError : kTextDim);
                }
                if (view.geometry.empty()) add("Fonte: nessuna (proposta provvisoria)", kWarning);
            }
            std::size_t holes = 0;
            for (const geo::Polygon& polygon : p->geometry) holes += polygon.holes.size();
            std::string selected = "nessuno";
            if (auto v = editor_->selected()) {
                selected = "parte " + std::to_string(v->part) + " anello " + std::to_string(v->ring) + " vertice " +
                           std::to_string(v->index);
            }
            add("Vertici: " + std::to_string(vertex_count(p->geometry)) + " in " + std::to_string(p->geometry.size()) +
                    " parti, " + std::to_string(holes) + " fori   selezionato: " + selected,
                kTextDim);
        }
        if (editor_->unsaved_changes() > 0) {
            add("MODIFICHE NON SALVATE: " + std::to_string(editor_->unsaved_changes()) + " (ultima: " + editor_->last_step() + ")",
                kWarning);
        } else {
            add("Nessuna modifica non salvata", kOk);
        }
        if (const editor::ReferenceLayer* layer = shown_reference()) {
            const editor::ReferenceFeature* hot = layer->at(cursor_);
            add("Riferimento: " + layer->dataset + "/" + layer->name + " (moderno, non storico)" +
                    (hot ? "  sotto il cursore: " + hot->name + " [" + hot->id + "]" : ""),
                kReferenceHot);
        } else {
            add("Riferimento: nessuno (L per mostrarlo)", kTextDim);
        }
        add(std::string("Aggancio ai vertici: ") + (snap_ ? "SI" : "NO") +
                (options_.author.empty() ? "   Autore: NESSUNO (salvataggio disabilitato)" : "   Autore: " + options_.author),
            options_.author.empty() ? kWarning : kTextDim);
        for (const editor::Message& m : editor_log_) {
            add("> " + m.text, m.severity == editor::Severity::Error ? kError
                               : m.severity == editor::Severity::Warning ? kWarning
                                                                         : kTextDim);
        }
        lines = fold_lines(lines);
        float width = 0;
        for (const std::string& l : lines) width = std::max(width, render::MapRenderer::measure_text({l}, s)[0]);
        const float line_h = 12.0f * s;
        const float x = static_cast<float>(w) - width - 2 * pad;
        const float y = top;
        renderer_->overlay_rect(x - pad, y, width + 3 * pad, line_h * static_cast<float>(lines.size()) + 2 * pad, kPanel);
        for (std::size_t i = 0; i < lines.size(); ++i) {
            renderer_->overlay_text(x, y + pad + line_h * static_cast<float>(i), {lines[i]}, s, colors[i]);
        }
    }
    if (prompt_done_) {
        const std::vector<std::string> box = fold_lines({prompt_label_, prompt_text_ + "_"});
        const auto size = render::MapRenderer::measure_text(box, s);
        const float bw = std::max(size[0], 420.0f * pixel_scale_) + 4 * pad;
        const float x = (static_cast<float>(w) - bw) * 0.5f, y = static_cast<float>(h) * 0.4f;
        renderer_->overlay_rect(x, y, bw, size[1] + 4 * pad, render::Rgba{12, 14, 16, 240});
        renderer_->overlay_text(x + 2 * pad, y + 2 * pad, box, s, kText);
    }
}

// --- automation ----------------------------------------------------------------------------

bool Application::run_editor_script(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) {
        std::cerr << "cannot open editor script " << path.generic_string() << "\n";
        return false;
    }
    std::string line;
    int number = 0;
    auto fail_line = [&](const std::string& message) {
        std::cerr << path.filename().string() << ":" << number << ": " << message << "\n";
        return false;
    };
    while (std::getline(in, line)) {
        ++number;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream words(line);
        std::string command;
        if (!(words >> command) || command[0] == '#') continue;
        std::cout << "script> " << line << "\n";
        std::string error;
        auto point = [&](geo::LonLat& p) { return static_cast<bool>(words >> p.lon >> p.lat); };
        const double tolerance = pixel_tolerance(7.0);
        // Political map commands (docs/political-map.md): same paths as a click,
        // Shift+click with F3, the close button and the tabs of the state card.
        if (command == "save" || command == "load") {  // saved games (docs/simulation.md)
            std::string name;
            words >> name;
            if (name.empty()) return fail_line(command + " NAME");
            if (name.find(".json") == std::string::npos) name += ".json";
            std::string err;
            const bool ok = command == "save" ? save_game(name, "script", err) : load_game(saves_dir_ / name, err);
            if (!ok) return fail_line(command + " " + name + ": " + err);
            continue;
        }
        if (command == "pause" || command == "speed") {  // the clock of the campaign (docs/simulation.md)
            std::string v;
            words >> v;
            if (command == "pause") clock_.set_paused(v != "off");
            else clock_.set_speed(std::atoi(v.c_str()));
            continue;
        }
        if (command == "armies" || command == "gallery") {  // the 3D miniatures (docs/miniatures.md)
            std::string v;
            words >> v;
            if (command == "armies") armies_3d_ = v != "2d";
            else mini_gallery_ = v != "off";
            load_miniatures();
            std::cout << "  miniatures: " << (minis_ready_ ? std::to_string(mini_meshes_.size()) + " models" : std::string("not loaded")) << ", armies "
                      << (armies_3d_ && minis_ready_ ? "3d" : "2d") << ", gallery " << (mini_gallery_ ? "on" : "off") << std::endl;
            continue;
        }
        if (command == "occupation") {  // the hatch of occupied provinces on the political map
            std::string v;
            words >> v;
            show_occupation_ = v != "off";
            continue;
        }
        if (command == "mapmode") {  // keys 1-9: physical, political, provinces, review, diagnostics, seas, economy, religion, evolution
            std::string m;
            words >> m;
            const std::map<std::string, render::MapMode> modes = {{"physical", render::MapMode::Physical},   {"political", render::MapMode::Political},
                                                                  {"provinces", render::MapMode::Provinces}, {"review", render::MapMode::Review},
                                                                  {"diagnostics", render::MapMode::Diagnostics}, {"seas", render::MapMode::Seas},
                                                                  {"economy", render::MapMode::Economy}, {"religion", render::MapMode::Religion},
                                                                  {"evolution", render::MapMode::Evolution}};
            const auto it = modes.find(m);
            if (it == modes.end()) return fail_line("mapmode physical|political|provinces|review|diagnostics|seas");
            apply_mode(it->second);
            continue;
        }
        if (command == "mouse") {  // a real motion event through handle(): hover, tooltips (window coordinates)
            float x = 0, y = 0;
            if (!(words >> x >> y)) return fail_line("mouse X Y");
            frame();
            SDL_Event e{};
            e.type = SDL_EVENT_MOUSE_MOTION;
            e.motion.x = x;
            e.motion.y = y;
            handle(e);
            std::cout << "  mouse " << x << ", " << y << ": army " << army_hover_ << std::endl;
            continue;
        }
        if (command == "click" || command == "wheel") {  // real press and release (or wheel) through handle(), window coordinates
            float x = 0, y = 0, amount = 1;
            if (!(words >> x >> y)) return fail_line(command + " X Y");
            words >> amount;
            frame();  // the interface of this frame, as the player sees it
            SDL_Event e{};
            e.type = SDL_EVENT_MOUSE_MOTION;
            e.motion.x = x;
            e.motion.y = y;
            handle(e);
            if (command == "wheel") {
                SDL_Event wh{};
                wh.type = SDL_EVENT_MOUSE_WHEEL;
                wh.wheel.y = amount;
                wh.wheel.mouse_x = x;
                wh.wheel.mouse_y = y;
                handle(wh);
            } else {
                for (const SDL_EventType t : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
                    SDL_Event b{};
                    b.type = t;
                    b.button.button = SDL_BUTTON_LEFT;
                    b.button.down = t == SDL_EVENT_MOUSE_BUTTON_DOWN;
                    b.button.x = x;
                    b.button.y = y;
                    handle(b);
                }
            }
            frame();
            std::cout << "  " << command << " " << x << ", " << y << ": panel " << (state_.open ? state_.owner + " / " + card_tab_title_ : std::string("closed"))
                      << ", journal " << (journal_open_ ? "open" : "closed") << ", mode " << static_cast<int>(mode_) << ", scroll " << card_scroll_
                      << ", zoom " << camera_->pixels_per_unit() << std::endl;
            continue;
        }
        if (command == "start") {  // start screen (docs/start-screen.md): real events through handle()
            std::string what;
            words >> what;
            if (scene_ != Scene::Start && what != "status") return fail_line("start: open the start screen first (menu open new_game)");
            auto send = [this](SDL_EventType type, float x, float y, float wheel = 0) {
                SDL_Event e{};
                e.type = type;
                if (type == SDL_EVENT_MOUSE_MOTION) {
                    e.motion.x = x;
                    e.motion.y = y;
                } else if (type == SDL_EVENT_MOUSE_WHEEL) {
                    e.wheel.y = wheel;
                    e.wheel.mouse_x = x;
                    e.wheel.mouse_y = y;
                } else {
                    e.button.button = SDL_BUTTON_LEFT;
                    e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                    e.button.x = x;
                    e.button.y = y;
                }
                handle(e);
            };
            if (what == "click" || what == "move" || what == "wheel" || what == "pick") {
                // click / move / wheel X Y in window coordinates; pick LON LAT on the map.
                float x = 0, y = 0;
                if (!(words >> x >> y)) return fail_line("start " + what + " X Y");
                if (what == "pick") {
                    const geo::Vec2 p = to_screen(geo::LonLat{x, y});
                    x = static_cast<float>(p.x) / pixel_scale_;
                    y = static_cast<float>(p.y) / pixel_scale_;
                }
                frame();  // the panels of this frame, as the player sees them
                send(SDL_EVENT_MOUSE_MOTION, x, y);
                if (what == "wheel") send(SDL_EVENT_MOUSE_WHEEL, x, y, 1.0f);
                if (what == "click" || what == "pick") {
                    send(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
                    send(SDL_EVENT_MOUSE_BUTTON_UP, x, y);
                }
            } else if (what == "type") {  // text into the search box, as typed
                std::string text;
                std::getline(words >> std::ws, text);
                start_tab_ = 1;
                start_search_focus_ = true;
                SDL_Event e{};
                e.type = SDL_EVENT_TEXT_INPUT;
                e.text.text = text.c_str();
                handle(e);
            } else if (what == "clear") {
                start_filter_.query.clear();
                start_refilter();
            } else if (what == "tab") {
                words >> start_tab_;
            } else if (what == "list") {  // click the n-th row of the list in view
                int n = 0;
                words >> n;
                if (n < 0 || n >= static_cast<int>(start_rows_.size())) return fail_line("start list: no row " + std::to_string(n));
                start_select_nation(start_catalog_.entries()[start_rows_[static_cast<std::size_t>(n)]].tag, true);
            } else if (what == "recommended") {
                int n = 0;
                words >> n;
                if (n < 0 || n >= static_cast<int>(start_recommended_.size())) return fail_line("start recommended: no shortcut " + std::to_string(n));
                start_select_nation(start_recommended_[static_cast<std::size_t>(n)], true);
            } else if (what == "random") {
                start_select_nation(game::random_nation(start_catalog_, start_random_seed_++), true);
            } else if (what == "save") {
                words >> start_save_;
            } else if (what == "play") {
                if (!start_play()) std::cout << "  start play refused: " << start_notice_ << "\n";
            } else if (what == "report") {  // the incomplete-nations report of the scenario in view (Markdown)
                std::string file;
                words >> file;
                std::ofstream out(file, std::ios::binary);
                const heraldry::Registry* registry = heraldry_ ? &*heraldry_ : nullptr;
                if (!campaign_ || !(out << game::incomplete_nations_report(*campaign_, start_catalog_, registry))) return fail_line("start report: cannot write " + file);
                std::cout << "  report: " << file << "\n";
            } else if (what != "status") {
                return fail_line("start click|move|wheel X Y|pick LON LAT|type TEXT|clear|tab N|list N|recommended N|random|save N|play|report FILE|status");
            }
            const game::NationEntry* e = start_catalog_.find(chosen_tag_);
            std::cout << "  start: scene " << (scene_ == Scene::Start ? "start" : scene_ == Scene::Map ? "map" : "menu") << ", scenario "
                      << (scenarios_.empty() ? std::string("-") : scenarios_[static_cast<std::size_t>(scenario_index_)].id) << ", nations "
                      << start_catalog_.entries().size() << " (" << start_catalog_.playable_count() << " playable), rows " << start_rows_.size()
                      << ", query \"" << start_filter_.query << "\", chosen " << (chosen_tag_.empty() ? "-" : chosen_tag_)
                      << (e ? (e->playable ? " (playable)" : " (blocked)") : "") << ", card " << (state_.open ? state_.owner : "closed") << ", player "
                      << (sim_ && scene_ == Scene::Map ? sim_->state().player : std::string("-")) << ", zoom " << camera_->pixels_per_unit()
                      << (start_notice_.empty() ? "" : ", notice: " + start_notice_) << std::endl;
            continue;
        }
        if (command == "window") {  // window size, as the Options menu sets it; the resize events go through handle()
            int w = 0, h = 0;
            if (!(words >> w >> h) || w < 320 || h < 240) return fail_line("window W H");
            SDL_SetWindowSize(window_, w, h);
            SDL_SyncWindow(window_);
            SDL_Event e;
            while (SDL_PollEvent(&e)) handle(e);
            std::cout << "  window " << camera_->viewport_width() << " x " << camera_->viewport_height() << " px" << std::endl;
            continue;
        }
        if (command == "rml") {  // RmlUi prototype (docs/rmlui-evaluation.md)
            std::string what;
            words >> what;
            if (what == "on") {
                if (!rml_start(error)) return fail_line(error);
            } else if (what == "off") {
                rml_stop();
            } else if (what == "reload") {
                if (error = rml_reload(); !error.empty()) return fail_line(error);
            } else if (what == "move" || what == "click" || what == "wheel" || what == "move-at" || what == "click-at" || what == "wheel-at") {
                // Real SDL events through handle(): the same path as the mouse.
                // "-at SELECTOR": at the centre of that element of the document.
                float x = 0, y = 0;
                if (what.size() > 3 && what.compare(what.size() - 3, 3, "-at") == 0) {
                    std::string selector;
                    std::getline(words >> std::ws, selector);
                    if (!rml_element_centre(selector, x, y)) return fail_line("rml: no visible element " + selector);
                    what.resize(what.size() - 3);
                    std::cout << "  " << selector << " at " << x << ", " << y << "\n";
                } else if (!(words >> x >> y)) {
                    return fail_line("rml " + what + " X Y (window coordinates)");
                }
                frame();  // a current layout, as after a drawn frame
                SDL_Event e{};
                e.type = SDL_EVENT_MOUSE_MOTION;
                e.motion.x = x;
                e.motion.y = y;
                handle(e);
                if (what == "click") {
                    for (const auto type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
                        SDL_Event b{};
                        b.type = type;
                        b.button.button = SDL_BUTTON_LEFT;
                        b.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                        b.button.x = x;
                        b.button.y = y;
                        handle(b);
                    }
                } else if (what == "wheel") {
                    SDL_Event w{};
                    w.type = SDL_EVENT_MOUSE_WHEEL;
                    w.wheel.y = 1.0f;
                    w.wheel.mouse_x = x;
                    w.wheel.mouse_y = y;
                    handle(w);
                }
                frame();
            } else if (what != "status") {
                return fail_line("rml on|off|reload|status|move X Y|click X Y|wheel X Y|move-at|click-at|wheel-at SELECTOR");
            }
            std::cout << "  rml: " << rml_status() << "; over ui " << (rml_over_ui() ? "yes" : "no") << "; clock "
                      << (clock_.paused() ? "paused" : "running") << ", speed " << clock_.speed() << "; card " << (state_.open ? state_.owner : "closed")
                      << "; zoom " << camera_->pixels_per_unit() << std::endl;
            continue;
        }
        if (command == "journal") {  // key J: the campaign journal (sim/journal.hpp)
            std::string v;
            words >> v;
            journal_open_ = v != "off";
            continue;
        }
        if (command == "army") {  // armies (docs/military.md): the same calls as the mouse and the keys
            std::string what, arg;
            words >> what >> arg;
            if (!sim_ || !military_rules_ || !movement_graph_) return fail_line("army needs a campaign and data/rules/military.json");
            auto& armies = sim_->state().armies;
            if (what == "select") {  // ID, or "last": the most recently raised
                selected_army_ = arg == "last" ? (armies.empty() ? 0 : armies.rbegin()->first) : std::stoull(arg);
                clear_route_preview();
                if (!armies.count(selected_army_)) return fail_line("army " + arg + " not found");
                std::cout << "  army " << selected_army_ << " in " << armies.at(selected_army_).province << "\n";
            } else if (what == "route") {  // PROVINCE: what a right click shows
                route_preview_to_ = arg;
                route_preview_ = sim::plan_route(sim_->state(), *military_rules_, *movement_graph_, selected_army_, arg);
                std::cout << "  route to " << arg << ": "
                          << (route_preview_.found ? std::to_string(route_preview_.provinces.size() - 1) + " provinces, " + std::to_string(route_preview_.days) + " days"
                                                   : "none, " + route_preview_.reason)
                          << "\n";
            } else if (what == "confirm") {  // Enter
                std::cout << "  " << (confirm_route() ? "ok: " + sim_->state().log.back().text : std::string("refused")) << "\n";
            } else if (what == "stop" || what == "disband" || what == "split" || what == "merge" || what == "commander") {  // the panel buttons
                const bool ok = run_army_action(what);
                std::cout << "  " << (ok ? "ok: " + sim_->state().log.back().text : std::string("refused")) << "\n";
            } else if (what == "where") {
                for (const auto& [id, a] : armies) {
                    std::cout << "  army " << id << " " << a.owner << " in " << a.province << " [" << a.regiments.size() << " regiments, " << a.men() << " men"
                              << (a.commander ? ", commander " + std::to_string(a.commander) : std::string{})
                              << (a.battle ? ", in battle " + std::to_string(a.battle) : std::string{}) << (a.retreating ? ", retreating" : "") << "]";
                    if (a.moving())
                        std::cout << " -> " << a.order.destination << " (next " << a.order.next << ", " << a.order.days_marched << " days marched, "
                                  << sim::days_to_arrival(sim_->state(), *military_rules_, *movement_graph_, a) << " to arrival)";
                    else
                        std::cout << " (no order)";
                    std::cout << "\n";
                }
            } else {
                return fail_line("army select|route|confirm|stop|disband|split|merge|commander|where");
            }
            continue;
        }
        if (command == "action") {  // a button of the state card (docs/economy.md)
            std::string id;
            words >> id;
            if (!sim_ || !economy_rules_) return fail_line("action needs a campaign");
            const game::MarketRules market_rules{goods_rules_ ? &*goods_rules_ : nullptr, trade_rules_ ? &*trade_rules_ : nullptr,
                                                 merchant_rules_ ? &*merchant_rules_ : nullptr, policy_rules_ ? &*policy_rules_ : nullptr};
            const sim::ActionResult r = game::run_card_action(sim_->state(), *economy_rules_, sim_->state().player, id, military_rules_ ? &*military_rules_ : nullptr,
                                                              diplomacy_rules_ ? &*diplomacy_rules_ : nullptr, movement_graph_.get(), &market_rules);
            std::cout << "  " << (r.ok ? "ok: " + sim_->state().log.back().text : "refused: " + r.reason) << std::endl;
            continue;
        }
        if (command == "advance") {  // simulate N days of the campaign (docs/simulation.md)
            int days = 0;
            if (!(words >> days) || days < 0 || !sim_) return fail_line("advance N (needs a campaign)");
            // The same path as the clock in the main loop: report, then the player's notices.
            const std::size_t log_from = sim_->state().log.size();
            const sim::AdvanceReport report = sim_->run(days);
            apply_report(report);
            queue_notices(log_from);
            std::cout << "  simulated " << report.days << " days, now " << sim::format_iso(sim_->state().date()) << "\n";
            for (const sim::Notice& n : sim::notices(sim_->state(), log_from))
                std::cout << "  notice" << (n.warning ? " (warning)" : "") << ": " << sim::format_iso(sim::from_serial(n.day)) << " " << n.text << "\n";
            continue;
        }
        if (command == "scene" || command == "menu") {  // main menu (docs/main-menu.md)
            if (!run_menu_command(line, error)) return fail_line(error);
            continue;
        }
        if (command == "pick") {
            geo::LonLat a;
            if (!point(a)) return fail_line("pick LON LAT");
            select_at(a);
            std::cout << "  state: " << (state_.owner.empty() ? std::string("(no holder)") : state_.owner) << "\n";
            continue;
        }
        if (command == "owner") {
            std::string id, tag;
            words >> id >> tag;
            if (!change_owner(id, tag == "none" ? std::string() : tag)) return fail_line("owner " + id + " " + tag + " failed");
            continue;
        }
        if (command == "expect-state") {
            std::string tag;
            words >> tag;
            const std::string actual = state_.owner.empty() ? "none" : state_.owner;
            if (actual != tag) return fail_line("expect-state " + tag + ", got " + actual);
            continue;
        }
        if (command == "close") {
            close_state_card();
            continue;
        }
        if (command == "emblems") {  // key C
            std::string v;
            words >> v;
            show_emblems_ = v != "off";
            continue;
        }
        if (command == "tab") {
            int tab = 0;
            if (!(words >> tab)) return fail_line("tab N");
            state_.tab = tab;  // as a click on the tab: it wins over a tab asked by the last selection
            card_tab_request_.clear();
            card_scroll_ = 0;
            continue;
        }
        if (command == "shot") {
            std::string file;
            words >> file;
            if (file.empty() || !save_screenshot(file)) return fail_line("shot FILE failed");
            continue;
        }
        if (command == "edit") {
            std::string id;
            words >> id;
            if (!start_editor(id) || !editing()) return fail_line("cannot edit " + id);
        } else if (command == "unlock") {
            std::string id;
            words >> id;
            if (!editor_) return fail_line("no editor session");
            editor_->unlock(id);
            if (!editor_->begin(id, error)) return fail_line(error);
        } else if (command == "layer") {
            std::string name;
            words >> name;
            show_reference(name);
        } else if (command == "view") {
            geo::LonLat c;
            double ppd = 0;
            if (!point(c) || !(words >> ppd)) return fail_line("view LON LAT PPD");
            camera_->set_pixels_per_unit(ppd);
            camera_->set_center(projection_->forward(c));
        } else if (command == "snap") {
            std::string v;
            words >> v;
            snap_ = v != "off";
        } else if (!editing()) {
            return fail_line("'" + command + "' needs 'edit ID' first");
        } else if (command == "move" || command == "insert" || command == "delete") {
            geo::LonLat a, b;
            if (!point(a)) return fail_line(command + " needs LON LAT");
            if (command == "move" && !point(b)) return fail_line("move needs LON LAT LON2 LAT2");
            std::string only;
            words >> only;
            const bool shared = only != "only";
            if (command == "insert") {
                if (!editor_->insert_vertex(a, tolerance, shared, error)) return fail_line(error);
            } else {
                const auto v = editor_->pick_vertex(a, tolerance);
                if (!v) return fail_line("no vertex near " + map::format_lonlat(a.lon, a.lat));
                const bool ok = command == "move" ? editor_->move_vertex(*v, snapped(b), shared, error)
                                                  : editor_->delete_vertex(*v, shared, error);
                if (!ok) return fail_line(error);
            }
        } else if (command == "adopt" || command == "adopt-id") {
            const editor::ReferenceLayer* layer = shown_reference();
            if (layer == nullptr) return fail_line("no reference layer shown ('layer NAME')");
            const editor::ReferenceFeature* f = nullptr;
            if (command == "adopt") {
                geo::LonLat a;
                if (!point(a)) return fail_line("adopt LON LAT");
                f = layer->at(a);
            } else {
                std::string id;
                words >> id;
                f = layer->find(id);
            }
            if (f == nullptr) return fail_line("no reference feature there");
            if (!editor_->adopt_reference(*layer, *f, land(), error)) return fail_line(error);
        } else if (command == "regenerate") {
            const geo::MultiPolygon* l = land();
            if (l == nullptr || !editor_->regenerate_drafts(*l, error)) return fail_line("regenerate: " + error);
        } else if (command == "undo") {
            if (!editor_->undo()) return fail_line("nothing to undo");
        } else if (command == "redo") {
            if (!editor_->redo()) return fail_line("nothing to redo");
        } else if (command == "save") {
            std::string note;
            std::getline(words, note);
            if (!note.empty() && note.front() == ' ') note.erase(0, 1);
            const editor::SaveResult result = editor_->save(note);
            std::cout << "save: " << result.message << "\n";
            if (!result.ok) return fail_line("save failed");
            if (!result.edited.empty() && !reimport()) return fail_line("re-import failed");
        } else if (command == "reload") {
            if (!editor_->reload(error)) return fail_line(error);
        } else if (command == "validate") {
            editor_validate();  // same as key V: reports only
        } else if (command == "select") {
            geo::LonLat a;
            if (!point(a)) return fail_line("select LON LAT");
            editor_->select(editor_->pick_vertex(a, tolerance));
        } else if (command == "expect") {
            // expect ID FIELD VALUE   (boundary_status, generation_method, geometry_source)
            std::string id, field, value;
            words >> id >> field >> value;
            const provinces::Province* p = editor_->dataset().find(id);
            if (p == nullptr) return fail_line("expect: no province " + id);
            std::string actual;
            if (field == "boundary_status") actual = std::string(sources::to_string(p->boundary_status));
            else if (field == "generation_method") actual = std::string(provinces::to_string(p->generation_method));
            else if (field == "geometry_source") actual = std::string(provinces::to_string(p->geometry_source));
            else return fail_line("expect: unknown field " + field);
            if (actual != value) return fail_line("expect " + id + " " + field + " = " + value + ", got " + actual);
        } else {
            return fail_line("unknown command '" + command + "'");
        }
        for (const editor::Message& m : editor_ ? editor_->check() : std::vector<editor::Message>{}) {
            if (m.severity == editor::Severity::Error) std::cout << "  check: " << m.text << "\n";
        }
    }
    return true;
}

}  // namespace aeternum::app

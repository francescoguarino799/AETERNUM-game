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
#include <map>
#include <set>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>  // os-close: the window's real close messages (phase 4.9B)
#endif

#include "app/application.hpp"
#include "game/war_card.hpp"
#include "game/war_overview.hpp"
#include "map/line_lod.hpp"
#include "app/process_memory.hpp"
#include "geo/geometry.hpp"
#include "geodata/geodata.hpp"
#include "importer/pipeline.hpp"
#include "map/text.hpp"
#include "provinces/io.hpp"
#include "provinces/provenance.hpp"
#include "provinces/sha256.hpp"
#include "provinces/topology.hpp"
#include "sim/heraldry_evolution.hpp"
#include "sim/journal.hpp"
#include "sim/political_events.hpp"
#include "sim/state_formation.hpp"
#include "sim/territory.hpp"
#include "sim/invariants.hpp"
#include "sim/treaties.hpp"
#include "sim/war_peace.hpp"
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
    place_names_ = game::PlaceNames(*world_);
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
        if (!running_) {  // phase 4.9B: the game was closed by a line before (a window close, an exit answered)
            std::cout << "script: the game has closed; line " << number << " and those after are not run" << std::endl;
            return true;
        }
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
            const bool ok = command == "save" ? save_game(name, game::SaveKind::Script, "", err) : load_game(saves_dir_ / name, err);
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
            else mini_gallery_ = v != "off", mini_gallery_page_ = v == "scenery" ? 1 : 0;
            load_miniatures();
            std::cout << "  miniatures: " << (minis_ready_ ? std::to_string(mini_meshes_.size()) + " models" : std::string("not loaded")) << ", armies "
                      << (armies_3d_ && minis_ready_ ? "3d" : "2d") << ", gallery " << (mini_gallery_ ? "on" : "off") << std::endl;
            continue;
        }
        if (command == "widelines") {  // phase 2.4, measurements only: the wide lines on or drawn one pixel thin
            std::string v;
            words >> v;
            wide_lines_ = v != "off";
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
            std::string first;
            words >> first;
            if (first == "off") {  // phase 2.6: the pointer leaves the window, as when the player moves it out
                frame();
                SDL_Event leave{};
                leave.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
                handle(leave);
                frame();
                std::cout << "  mouse off: map hover " << (cursor_on_map_ ? "on" : "off") << std::endl;
                continue;
            }
            float x = 0, y = 0;
            try {
                x = std::stof(first);
            } catch (const std::exception&) {
                return fail_line("mouse X Y|off");
            }
            if (!(words >> y)) return fail_line("mouse X Y|off");
            frame();
            SDL_Event e{};
            e.type = SDL_EVENT_MOUSE_MOTION;
            e.motion.x = x;
            e.motion.y = y;
            handle(e);
            std::cout << "  mouse " << x << ", " << y << ": army " << army_hover_ << std::endl;
            continue;
        }
        if (command == "minimap") {  // N: a real click on control N under the minimap (0 emblems, 1 legend, 2 world, 3 commands, 4 layers)
            std::size_t n = 0;
            frame();  // the layout of the HUD exists after a frame
            if (!(words >> n) || n >= hud_.minimap_controls.size()) return fail_line("minimap N (0-4)");
            const game::ScreenBox& b = hud_.minimap_controls[n];
            const float x = (b.x0 + b.x1) * 0.5f / pixel_scale_, y = (b.y0 + b.y1) * 0.5f / pixel_scale_;
            const std::uint64_t before = map_selections_;
            for (const SDL_EventType type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
                SDL_Event e{};
                e.type = type;
                e.button.button = SDL_BUTTON_LEFT;
                e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                e.button.x = x;
                e.button.y = y;
                handle(e);
            }
            frame();
            std::cout << "  minimap " << n << ": political legend " << (show_legend_ ? "on" : "off") << ", map legend " << (show_mode_legend_ ? "on" : "off")
                      << ", emblems " << (show_emblems_ ? "on" : "off") << ", help " << (show_help_ ? "on" : "off") << ", legend drawn "
                      << (legend_box_.x1 > legend_box_.x0 ? "yes" : "no") << (map_selections_ != before ? ", MAP SELECTED" : "") << std::endl;
            if (map_selections_ != before) return fail_line("minimap: the click reached the map");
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
                      << ", journal " << (journal_open_ ? "open" : "closed") << ", mode " << static_cast<int>(mode_) << ", scroll " << (ui_ ? ui_->state("card.page").scroll : 0.0f)
                      << ", zoom " << camera_->pixels_per_unit() << std::endl;
            continue;
        }
        if (command == "start") {  // start screen (docs/start-screen.md): real events through handle()
            std::string what;
            words >> what;
            if (shell_.scene() != Scene::Start && what != "status" && what != "expect") return fail_line("start: open the start screen first (menu open new_game)");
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
            } else if (what == "drag") {  // phase 4.7: press, move, release: a drag of the map (it must select nothing)
                float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
                if (!(words >> x0 >> y0 >> x1 >> y1)) return fail_line("start drag X0 Y0 X1 Y1");
                frame();
                send(SDL_EVENT_MOUSE_MOTION, x0, y0);
                send(SDL_EVENT_MOUSE_BUTTON_DOWN, x0, y0);
                for (int i = 1; i <= 8; ++i) {
                    SDL_Event e{};
                    e.type = SDL_EVENT_MOUSE_MOTION;
                    e.motion.x = x0 + (x1 - x0) * static_cast<float>(i) / 8.0f;
                    e.motion.y = y0 + (y1 - y0) * static_cast<float>(i) / 8.0f;
                    e.motion.xrel = (x1 - x0) / 8.0f;
                    e.motion.yrel = (y1 - y0) / 8.0f;
                    handle(e);
                }
                send(SDL_EVENT_MOUSE_BUTTON_UP, x1, y1);
            } else if (what == "key") {  // phase 4.7: up | down | escape | enter | h, as pressed
                std::string k;
                words >> k;
                SDL_Event e{};
                e.type = SDL_EVENT_KEY_DOWN;
                e.key.down = true;
                e.key.key = k == "up" ? SDLK_UP : k == "down" ? SDLK_DOWN : k == "escape" ? SDLK_ESCAPE : k == "enter" ? SDLK_RETURN : k == "h" ? SDLK_H : 0;
                if (e.key.key == 0) return fail_line("start key up|down|escape|enter|h");
                frame();
                handle(e);
            } else if (what == "sort") {  // phase 4.7: name | territory
                std::string order;
                words >> order;
                start_filter_.sort = order == "territory" ? game::StartFilter::Sort::Territory : game::StartFilter::Sort::Name;
                start_refilter();
            } else if (what == "expect") {  // phase 4.7: chosen TAG|none, confirmed TAG|none, scene start|map, player TAG, notice WORD
                std::string field, value;
                words >> field >> value;
                std::string actual;
                if (field == "chosen") actual = country_selection_.highlighted.empty() ? "none" : country_selection_.highlighted;
                else if (field == "confirmed") actual = country_selection_.confirmed.empty() ? "none" : country_selection_.confirmed;
                else if (field == "scene") actual = shell_.scene() == Scene::Start ? "start" : shell_.scene() == Scene::Map ? "map" : "menu";
                else if (field == "player") actual = sim_ ? sim_->state().player : std::string("none");
                else if (field == "notice") actual = start_notice_.find(value) != std::string::npos ? value : start_notice_;
                else return fail_line("start expect chosen|confirmed|scene|player|notice VALUE");
                if (actual != value) return fail_line("start expect " + field + ": expected " + value + ", got " + actual);
                std::cout << "  expect " << field << " " << value << ": ok" << std::endl;
            } else if (what == "type") {  // text into the search box, as typed
                std::string text;
                std::getline(words >> std::ws, text);
                start_tab_ = 1;  // phase 2.14: the search is a text field of the components; the text goes into its value
                start_filter_.query += text;
                start_refilter();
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
                return fail_line("start click|move|wheel X Y|pick LON LAT|drag X0 Y0 X1 Y1|key K|sort name|territory|expect F V|type TEXT|clear|tab N|list N|recommended N|random|save N|play|report FILE|status");
            }
            const game::NationEntry* e = start_catalog_.find(chosen_tag_);
            std::cout << "  start: scene " << (shell_.scene() == Scene::Start ? "start" : shell_.scene() == Scene::Map ? "map" : "menu") << ", scenario "
                      << (scenarios_.empty() ? std::string("-") : scenarios_[static_cast<std::size_t>(scenario_index_)].id) << ", nations "
                      << start_catalog_.entries().size() << " (" << start_catalog_.playable_count() << " playable), rows " << start_rows_.size()
                      << ", query \"" << start_filter_.query << "\", chosen " << (chosen_tag_.empty() ? "-" : chosen_tag_)
                      << ", confirmed " << (country_selection_.confirmed.empty() ? "-" : country_selection_.confirmed)
                      << (e ? (e->playable ? " (playable)" : " (blocked)") : "") << ", card " << (state_.open ? state_.owner : "closed") << ", player "
                      << (sim_ && shell_.scene() == Scene::Map ? sim_->state().player : std::string("-")) << ", zoom " << camera_->pixels_per_unit()
                      << (start_notice_.empty() ? "" : ", notice: " + start_notice_) << std::endl;
            continue;
        }
        if (command == "card") {  // phase 2.7: "card inventory [TAG]": the tabs, rows and actions the national panel has for a state
            std::string what, tag;
            words >> what >> tag;
            if (what == "check") {  // phase 2.9: the model the panel shows (maybe reused) against one built now: never stale
                frame();
                if (!state_.open) return fail_line("card check: no panel open");
                const auto text = [](const game::StateCard& k) {
                    std::string out = k.title + "|" + k.subtitle + "|" + k.government;
                    const auto rows = [&](const std::vector<game::CardRow>& v) {
                        for (const game::CardRow& r : v) out += "|" + r.label + "=" + r.value + "(" + r.note + ")";
                    };
                    rows(k.head.rows);
                    rows(k.facts);
                    rows(k.fact_notes);
                    for (const game::CardTab& tb : k.tabs) {
                        out += "#" + tb.title;
                        for (const game::CardSection& sec : tb.sections) {
                            out += "/" + sec.title;
                            rows(sec.rows);
                        }
                        for (const game::CardAction& ac : tb.actions) out += "!" + ac.id + (ac.enabled ? "+" : "-") + ac.reason;
                    }
                    for (const game::CardChart& ch : k.charts) out += "~" + ch.section + std::to_string(ch.points.size());
                    return out;
                };
                game::StateCard fresh;
                if (!build_card(fresh, card_shown_)) return fail_line("card check: no model");
                // Phase 2.11: what the player sees first: the header, the facts and the tab shown, as the panel holds them
                // now. Then the parts still waiting (a hidden tab not yet rebuilt since the game moved on) are rebuilt and
                // the whole model, composed from its parts, must equal the one built at once by build_card.
                const auto shown_tab = [&](const game::StateCard& k) {
                    game::StateCard v = k;
                    v.tabs.clear();
                    for (const game::CardTab& tb : k.tabs)
                        if (tb.title == card_tab_title_) v.tabs.push_back(tb);
                    return text(v);
                };
                const bool shown_same = shown_tab(fresh) == shown_tab(card_model_);
                std::string pending;
                if (card_cache_on_ && card_parts_.built[0]) {
                    for (std::size_t i = 0; i < game::kCardParts; ++i)
                        if (card_parts_.stale[i] || !card_parts_.built[i]) {
                            pending += std::string(pending.empty() ? "" : ",") + game::card_part_name(static_cast<game::CardPart>(i));
                            if (!build_card_part(card_parts_, static_cast<game::CardPart>(i), card_shown_)) return fail_line("card check: a part cannot be built");
                        }
                    card_model_ = compose_card(card_parts_);
                }
                const bool same = text(fresh) == text(card_model_);
                std::cout << "  card check: " << card_model_.title << ", tab «" << card_tab_title_ << "» and header " << (shown_same ? "equal to" : "STALE against")
                          << " a model built now; parts waiting " << (pending.empty() ? "none" : pending) << "; whole model " << (same ? "equal to" : "DIFFERENT from")
                          << " build_card (" << text(fresh).size() << " characters); cache " << (card_cache_on_ ? "on" : "off") << ", built " << card_cache_.builds
                          << ", reused " << card_cache_.hits << ", parts built " << card_parts_.builds << std::endl;
                if (!shown_same) return fail_line("card check: the panel shows a stale model");
                if (!same) {
                    for (const game::CardTab& tb : fresh.tabs) {
                        const auto it = std::find_if(card_model_.tabs.begin(), card_model_.tabs.end(), [&](const game::CardTab& o) { return o.title == tb.title; });
                        if (it == card_model_.tabs.end()) std::cout << "  card check: tab «" << tb.title << "» missing from the parts" << std::endl;
                    }
                    return fail_line("card check: the model composed from parts differs from build_card");
                }
                // Phase 2.12: the bar's titles of the state played (its base and card_part_titles) against build_card's.
                if (sim_ && !sim_->state().player.empty())
                    if (const auto at = nation_province(sim_->state().player)) {
                        const game::StateSelection sel{at, sim_->state().player, true, 0};
                        const auto titles = [](const game::StateCard& c) {
                            std::vector<std::string> out;
                            for (const game::CardTab& tb : c.tabs) out.push_back(tb.title);
                            return out;
                        };
                        game::StateCard whole;
                        game::CardParts bar;
                        if (build_card(whole, sel) && build_card_part(bar, game::CardPart::Base, sel)) {
                            for (std::size_t i = 1; i < game::kCardParts; ++i)
                                for (std::string& title : card_part_titles(bar, static_cast<game::CardPart>(i))) bar.tabs[i].push_back(game::CardTab{std::move(title), {}, {}});
                            const bool bar_same = titles(compose_card(bar)) == titles(whole);
                            std::cout << "  card check: bar titles of " << sim_->state().player << " " << (bar_same ? "equal to" : "DIFFERENT from") << " build_card (" << whole.tabs.size() << " tabs:";
                            for (std::size_t t = 0; t < whole.tabs.size(); ++t) std::cout << " " << t << "=" << whole.tabs[t].title;  // P2: for "tab N" in scripts
                            std::cout << ")" << std::endl;
                            if (!bar_same) return fail_line("card check: the bar's titles differ from build_card");
                        }
                    }
                continue;
            }
            if (what == "cache") {  // phase 2.9: "card cache on|off|whole|status": the reuse of the panel's model
                // Phase 2.11: on = by parts (the game's way); whole = the whole model reused as in 2.9–2.10 (measuring).
                if (tag == "on") card_cache_on_ = true, card_parts_on_ = true;
                else if (tag == "whole") card_cache_on_ = true, card_parts_on_ = false;
                else if (tag == "off") card_cache_on_ = false;
                else if (tag != "status") return fail_line("card cache on|off|whole|status");
                card_cache_.clear();
                card_parts_ = game::CardParts{};
                player_parts_ = game::CardParts{};
                frame();
                std::cout << "  card cache: " << (!card_cache_on_ ? "off" : card_parts_on_ ? "on (by parts)" : "whole (2.10)") << ", built " << card_cache_.builds << " times, reused "
                          << card_cache_.hits << " times, revision " << card_revision_ << std::endl;
                continue;
            }
            if (what == "status") {  // what the national panel shows now
                frame();
                std::cout << "  card: " << (state_.open ? state_.owner + " / " + card_tab_title_ : std::string("closed")) << (card_drawn_ ? ", drawn" : "")
                          << ", scroll " << (ui_ ? ui_->state("card.page").scroll : 0.0f) << ", confirm " << (card_confirm_action_.empty() ? std::string("none") : card_confirm_action_)
                          << ", province panel " << (province_panel_open_ && province_selected_ ? world_->provinces[*province_selected_].id : std::string("closed"))
                          << ", log " << (sim_ ? sim_->state().log.size() : 0) << std::endl;
                continue;
            }
            if (what != "inventory") return fail_line("card inventory [TAG] | card status");
            if (tag.empty() && sim_) tag = sim_->state().player;
            const auto at = nation_province(tag);
            if (!at) return fail_line("card inventory: no province held by " + tag);
            game::StateCard card;
            if (!build_card(card, game::StateSelection{at, tag, true, 0})) return fail_line("card inventory: no card for " + tag);
            int actions = 0, disabled = 0, rows = 0;
            std::cout << "  card " << tag << " (" << card.title << "): tabs " << (card.is_state ? "Panoramica" : "");
            for (const game::CardTab& t : card.tabs) std::cout << " | " << t.title;
            std::cout << "\n";
            for (const game::CardTab& t : card.tabs) {
                int tab_rows = 0;
                for (const game::CardSection& s : t.sections) tab_rows += static_cast<int>(s.rows.size());
                rows += tab_rows;
                std::cout << "    tab " << t.title << ": " << t.sections.size() << " sections, " << tab_rows << " rows, " << t.actions.size() << " actions\n";
                for (const game::CardAction& a : t.actions) {
                    ++actions;
                    if (!a.enabled) ++disabled;
                    std::cout << "      action " << a.id << " \"" << a.label << "\" " << (a.enabled ? "enabled" : "disabled: " + a.reason) << "\n";
                }
            }
            std::cout << "  card inventory " << tag << ": " << (card.tabs.size() + (card.is_state ? 1 : 0)) << " tabs, " << rows << " rows, " << actions << " actions, "
                      << disabled << " disabled, " << card.charts.size() << " charts, head rows " << card.head.rows.size() << ", facts " << card.facts.size() << std::endl;
            continue;
        }
        if (command == "exit") {  // phase 2.7: ends the game after the script, without --screenshot (which hides the window)
            running_ = false;
            std::cout << "  exit" << std::endl;
            return true;
        }
        if (command == "window" && line.find("status") != std::string::npos) {
            // Phase 2.7: what the window and the display really are (fullscreen and density): logical and physical sizes,
            // the display's bounds and mode, the flags, the scales SDL reports, and what the game uses.
            frame();
            int lw = 0, lh = 0, pw = 0, ph = 0, x = 0, y = 0;
            SDL_GetWindowSize(window_, &lw, &lh);
            SDL_GetWindowSizeInPixels(window_, &pw, &ph);
            SDL_GetWindowPosition(window_, &x, &y);
            const SDL_DisplayID display = SDL_GetDisplayForWindow(window_);
            SDL_Rect bounds{};
            SDL_GetDisplayBounds(display, &bounds);
            const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(display);
            const SDL_WindowFlags flags = SDL_GetWindowFlags(window_);
            std::cout << "  window status: logical " << lw << "x" << lh << ", pixels " << pw << "x" << ph << ", at " << x << "," << y << "; display " << display << " bounds "
                      << bounds.w << "x" << bounds.h << " at " << bounds.x << "," << bounds.y << ", desktop mode "
                      << (desktop ? std::to_string(desktop->w) + "x" + std::to_string(desktop->h) : std::string("?")) << "; fullscreen "
                      << ((flags & SDL_WINDOW_FULLSCREEN) != 0 ? "yes" : "no") << ", hidden " << ((flags & SDL_WINDOW_HIDDEN) != 0 ? "yes" : "no")
                      << "; display scale " << SDL_GetWindowDisplayScale(window_) << ", pixel density " << SDL_GetWindowPixelDensity(window_) << "; game: view "
                      << camera_->viewport_width() << "x" << camera_->viewport_height() << ", pixel scale " << pixel_scale_ << ", interface scale "
                      << (ui_ ? ui_->scale() : 0.0f) << std::endl;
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
        if (command == "gpu") {  // phase 2.8: on | off | status: the GPU timer queries (render/gpu_timer.hpp)
            std::string what;
            words >> what;
            if (!gpu_timer_) return fail_line("gpu: no timer");
            if (what == "on") gpu_timer_->set_enabled(!options_.no_gpu_timer);
            else if (what == "off") gpu_timer_->set_enabled(false);
            else if (what != "status") return fail_line("gpu on|off|status");
            for (int i = 0; i < 8; ++i) frame();
            const auto samples = gpu_timer_->take();
            int swap = 0;
            (void)SDL_GL_GetSwapInterval(&swap);
            std::cout << "  gpu: timer queries " << (gpu_timer_->supported() ? "supported" : "not available") << ", " << (gpu_timer_->enabled() ? "on" : "off") << ", "
                      << samples.size() << " frames measured of 8, " << gpu_timer_->dropped() << " dropped so far; renderer "
                      << reinterpret_cast<const char*>(gl::GetString(gl::kRenderer)) << ", OpenGL " << reinterpret_cast<const char*>(gl::GetString(gl::kVersion)) << ", vsync "
                      << (swap != 0 ? "on" : "off") << std::endl;
            continue;
        }
        if (command == "bench" && words.peek() != EOF) {
            // Phase 2.8: "bench skip territory,emblem,relations,charts|none": parts of the national panel left undrawn
            // (the layout does not change) for the next benches, to measure each one.
            const std::streampos at = words.tellg();
            std::string first;
            words >> first;
            if (first == "clock") {  // phase 2.11: "bench clock on|off": the calendar runs during the benches (as "tick")
                std::string v;
                words >> v;
                bench_clock_ = v == "on";
                std::cout << "  bench clock: " << (bench_clock_ ? "the calendar runs between the frames (real time)" : "off") << std::endl;
                continue;
            }
            if (first == "skip") {
                std::string list;
                words >> list;
                bench_skip_ = 0;
                for (std::size_t p = 0; p <= list.size();) {
                    std::size_t q = list.find(',', p);
                    if (q == std::string::npos) q = list.size();
                    const std::string part = list.substr(p, q - p);
                    if (part == "territory") bench_skip_ |= kSkipTerritory;
                    else if (part == "emblem") bench_skip_ |= kSkipEmblem;
                    else if (part == "relations") bench_skip_ |= kSkipRelations;
                    else if (part == "charts") bench_skip_ |= kSkipCharts;
                    else if (part == "hud") bench_skip_ |= kSkipHud;
                    else if (part == "page") bench_skip_ |= kSkipPage;
                    else if (part != "none" && !part.empty()) return fail_line("bench skip territory,emblem,relations,charts,hud,page|none");
                    p = q + 1;
                }
                std::cout << "  bench skip: " << (list.empty() ? "none" : list) << std::endl;
                continue;
            }
            words.clear();
            words.seekg(at);
        }
        if (command == "bench") {  // N frames: frame time between two glFinish, the panel's CPU time, private memory
            int n = 0;
            std::string label;
            if (!(words >> n) || n < 10) return fail_line("bench N [LABEL] (N >= 10)");
            words >> label;
            // Phase 2.8: the GPU timer on for the warm-up and the frames (results read when back, a frame or two later).
            const bool gpu_was = gpu_timer_ && gpu_timer_->enabled();
            if (gpu_timer_) {
                gpu_timer_->set_enabled(!options_.no_gpu_timer);
                gpu_timer_->reset_counts();
            }
            for (int i = 0; i < 20; ++i) frame();  // warm-up: atlases, emblems, offscreen maps
            if (gpu_timer_) {  // the warm-up's results are all back after a glFinish: none is counted with the frames
                if (gl::Finish) gl::Finish();
                (void)gpu_timer_->take();
                gpu_timer_->reset_counts();
            }
            std::vector<double> left_ms;
            std::vector<PanelProfile> parts;  // phase 2.9: the national panel by part
            std::vector<game::WarTabLaps> war_laps;  // phase 2.10: the war tab's model by part (meaningful with "card cache off")
            std::vector<double> frame_ms, panel_ms, replay_ms, build_ms, place_ms, labels_ms, map_ms, tip_ms, chrome_ms, messages_ms, toasts_ms, province_ms;
            std::vector<double> armies_ms, layout_ms;  // P1: the armies' drawing and, in it, the layout
            const double freq = static_cast<double>(SDL_GetPerformanceFrequency());
            std::vector<double> rebuild_ms;  // phase 2.11: the model's rebuild in the frames that had one
            int rebuild_frames = 0, parts_built = 0;
            const std::uint64_t days_before = sim_ ? sim_->state().days_run : 0;
            Uint64 clock_last = SDL_GetTicksNS();
            for (int i = 0; i < n; ++i) {
                if (gl::Finish) gl::Finish();
                if (bench_clock_) {  // the calendar's step, outside the measured frame (the simulation is not the interface)
                    const Uint64 now = SDL_GetTicksNS();
                    step_simulation(static_cast<double>(now - clock_last) / 1e9);
                    clock_last = now;
                }
                card_parts_built_frame_ = 0;
                card_parts_ms_frame_ = 0;
                const Uint64 t0 = SDL_GetPerformanceCounter();
                frame();
                if (card_parts_built_frame_ > 0) {
                    ++rebuild_frames;
                    parts_built += card_parts_built_frame_;
                    rebuild_ms.push_back(card_parts_ms_frame_);
                }
                if (gl::Finish) gl::Finish();
                frame_ms.push_back(static_cast<double>(SDL_GetPerformanceCounter() - t0) * 1000.0 / freq);
                panel_ms.push_back(panel_cpu_ms_);
                replay_ms.push_back(ui_end_cpu_ms_);
                build_ms.push_back(label_build_ms_);
                place_ms.push_back(label_place_ms_);
                labels_ms.push_back(label_draw_ms_);
                map_ms.push_back(map_cpu_ms_);
                armies_ms.push_back(armies_cpu_ms_);
                layout_ms.push_back(legibility_stats_.ms);
                tip_ms.push_back(map_tooltip_ms_);
                chrome_ms.push_back(chrome_cpu_ms_);
                messages_ms.push_back(messages_cpu_ms_);
                toasts_ms.push_back(toasts_cpu_ms_);
                province_ms.push_back(province_panel_ms_);
                left_ms.push_back(left_column_ms_);
                parts.push_back(panel_profile_);
                war_laps.push_back(game::war_tab_laps());
            }
            auto stat = [](std::vector<double> v) {
                if (v.empty()) return std::pair{0.0, 0.0};
                std::sort(v.begin(), v.end());
                double sum = 0;
                for (const double x : v) sum += x;
                return std::pair{sum / static_cast<double>(v.size()), v[static_cast<std::size_t>(0.95 * static_cast<double>(v.size() - 1))]};
            };
            const auto f = stat(frame_ms), p = stat(panel_ms), r = stat(replay_ms);
            char text[600];
            std::snprintf(text, sizeof text,
                          "  bench %s: %d frames %dx%d, frame mean %.2f ms p95 %.2f ms; panel CPU mean %.3f ms p95 %.3f ms; components replay mean %.3f ms "
                          "p95 %.3f ms; private memory %.1f MB",
                          label.c_str(), n, camera_->viewport_width(), camera_->viewport_height(), f.first, f.second, p.first, p.second, r.first, r.second,
                          static_cast<double>(private_memory_bytes()) / 1048576.0);
            std::cout << text << std::endl;
            // Phase 2.4: the parts of the map (CPU time; the GPU's is in the frame time).
            const auto b = stat(build_ms), pl = stat(place_ms), dr = stat(labels_ms), m = stat(map_ms), tp = stat(tip_ms);
            std::snprintf(text, sizeof text,
                          "  bench %s map: labels build mean %.3f p95 %.3f ms, collisions mean %.3f p95 %.3f ms, queueing mean %.3f p95 %.3f ms (%zu "
                          "labels); map pass submit mean %.3f p95 %.3f ms; map tooltip mean %.3f p95 %.3f ms; wide border segments %zu",
                          label.c_str(), b.first, b.second, pl.first, pl.second, dr.first, dr.second, label_count_, m.first, m.second, tp.first, tp.second,
                          renderer_->group_border_segments(map::line_lod_level(camera_->pixels_per_unit(), 1.0)));
            std::cout << text << std::endl;
            {  // P1: the armies (figures, standards, scenes, marks) and, inside, the layout (groups, fits, collisions)
                const auto ar = stat(armies_ms), la = stat(layout_ms);
                std::snprintf(text, sizeof text, "  bench %s armies: draw mean %.3f p95 %.3f ms; layout mean %.3f p95 %.3f ms (%s)", label.c_str(), ar.first, ar.second, la.first,
                              la.second, legibility_ ? "on" : "off");
                std::cout << text << std::endl;
            }
            // Phase 2.5: the HUD's chrome (bar, column, minimap, drawn at once), the messages' preview, the toasts; and the
            // last rebuild of what the bar knows of the state played (at most every 2 s).
            const auto ch = stat(chrome_ms), me = stat(messages_ms), to = stat(toasts_ms);
            std::snprintf(text, sizeof text,
                          "  bench %s hud: chrome mean %.3f p95 %.3f ms; messages mean %.3f p95 %.3f ms; toasts mean %.3f p95 %.3f ms; player view rebuild %.3f ms",
                          label.c_str(), ch.first, ch.second, me.first, me.second, to.first, to.second, player_view_ms_);
            std::cout << text << std::endl;
            // Phase 2.6: the province panel (drawing, with its model cached) and the last build of a province's model.
            const auto pr = stat(province_ms);
            std::snprintf(text, sizeof text, "  bench %s province: panel mean %.3f p95 %.3f ms; model build (last) %.3f ms; neighbour outlines %zu", label.c_str(), pr.first,
                          pr.second, province_view_ms_, neighbour_features_.size());
            std::cout << text << std::endl;
            // Phase 2.9: the national panel by part (means; the model is rebuilt from the simulation every frame).
            {
                PanelProfile sum;
                for (const PanelProfile& q : parts) {
                    sum.base += q.base, sum.symbol += q.symbol, sum.economy += q.economy, sum.war += q.war, sum.diplomacy += q.diplomacy, sum.trade += q.trade;
                    sum.court += q.court, sum.politics += q.politics, sum.order += q.order, sum.header += q.header, sum.measure += q.measure, sum.draw += q.draw;
                }
                const double k = parts.empty() ? 1.0 : static_cast<double>(parts.size());
                std::vector<double> model;
                for (const PanelProfile& q : parts) model.push_back(q.model());
                const auto mm = stat(model);
                std::snprintf(text, sizeof text,
                              "  bench %s panel parts: model mean %.3f p95 %.3f ms (base %.3f, symbol %.3f, economy %.3f, war %.3f, diplomacy %.3f, trade %.3f, court %.3f, politics %.3f, order %.3f); header %.3f, measure %.3f, draw %.3f ms",
                              label.c_str(), mm.first, mm.second, sum.base / k, sum.symbol / k, sum.economy / k, sum.war / k, sum.diplomacy / k, sum.trade / k, sum.court / k, sum.politics / k,
                              sum.order / k, sum.header / k, sum.measure / k, sum.draw / k);
                // Phase 2.10: medians too (a mean can hide a few slow frames), for the panel and its drawing pass.
                const auto pct = [](std::vector<double> v, double q) {
                    if (v.empty()) return 0.0;
                    std::sort(v.begin(), v.end());
                    return v[static_cast<std::size_t>(q * static_cast<double>(v.size() - 1))];
                };
                std::vector<double> draws;
                for (const PanelProfile& q : parts) draws.push_back(q.draw);
                char line2[300];  // its own buffer: 'text' still holds the parts, printed below
                std::snprintf(line2, sizeof line2, "  bench %s panel percentiles: panel CPU p50 %.3f p95 %.3f ms; page drawing p50 %.3f p95 %.3f ms", label.c_str(), pct(panel_ms, 0.5),
                              pct(panel_ms, 0.95), pct(draws, 0.5), pct(draws, 0.95));
                std::cout << line2 << std::endl;
                // Phase 2.11: the tail (p99, maximum) of the panel, the frame and the chrome, and the model's rebuilds:
                // in how many frames, how many a second, how long.
                double seconds = 0;
                for (const double x : frame_ms) seconds += x / 1000.0;
                char line3[600];
                std::snprintf(line3, sizeof line3,
                              "  bench %s panel tail: panel CPU p50 %.3f p95 %.3f p99 %.3f max %.3f ms; frame p50 %.2f p95 %.2f p99 %.2f max %.2f ms; chrome p99 %.3f max %.3f ms; "
                              "model rebuilds in %d of %d frames (%.1f a second, %d parts), rebuild p50 %.3f p95 %.3f max %.3f ms; cache %s; days simulated %llu",
                              label.c_str(), pct(panel_ms, 0.5), pct(panel_ms, 0.95), pct(panel_ms, 0.99), pct(panel_ms, 1.0), pct(frame_ms, 0.5), pct(frame_ms, 0.95),
                              pct(frame_ms, 0.99), pct(frame_ms, 1.0), pct(chrome_ms, 0.99), pct(chrome_ms, 1.0), rebuild_frames, n,
                              seconds > 0 ? rebuild_frames / seconds : 0.0, parts_built, pct(rebuild_ms, 0.5), pct(rebuild_ms, 0.95), pct(rebuild_ms, 1.0),
                              !card_cache_on_ ? "off" : card_parts_on_ ? "by parts" : "whole", static_cast<unsigned long long>((sim_ ? sim_->state().days_run : 0) - days_before));
                std::cout << line3 << std::endl;
                std::string laps = "  bench " + label + " war tab model parts (ms, mean):";
                for (int wk = 0; wk < game::WarTabLaps::kParts; ++wk) {
                    double wsum = 0;
                    for (const game::WarTabLaps& w : war_laps) wsum += w.ms[wk];
                    char part[64];
                    std::snprintf(part, sizeof part, " %s %.3f", game::WarTabLaps::kNames[wk], war_laps.empty() ? 0.0 : wsum / static_cast<double>(war_laps.size()));
                    laps += part;
                }
                std::cout << laps << std::endl;
                std::cout << "  bench " << label << " panel model cache: " << (card_cache_on_ ? "on" : "off") << ", built " << card_cache_.builds << ", reused " << card_cache_.hits << " (since the start)" << std::endl;
                std::cout << text << std::endl;
            }
            // Phase 2.8: the left column (journal, army, war) on the components, and the GPU's time of the same frames.
            const auto lc = stat(left_ms);
            std::snprintf(text, sizeof text, "  bench %s left: journal, army and war panels mean %.3f p95 %.3f ms; national panel parts left out: %d", label.c_str(), lc.first,
                          lc.second, bench_skip_);
            std::cout << text << std::endl;
            if (gpu_timer_ && gpu_timer_->enabled()) {
                const auto samples = gpu_timer_->take();  // after the last glFinish: every result is back
                std::vector<double> g_frame;
                std::array<std::vector<double>, render::GpuTimer::kParts> g_part;
                for (const auto& smp : samples) {
                    g_frame.push_back(smp.frame_ms);
                    for (std::size_t k = 0; k < g_part.size(); ++k) g_part[k].push_back(smp.part_ms[k]);
                }
                const auto gf = stat(g_frame), go = stat(g_part[0]), gm = stat(g_part[1]), ga = stat(g_part[2]), gi = stat(g_part[3]);
                int swap = 0;
                (void)SDL_GL_GetSwapInterval(&swap);
                std::snprintf(text, sizeof text,
                              "  bench %s gpu: %zu of %d frames measured (%d not back in time), frame mean %.3f p95 %.3f ms; offscreen %.3f/%.3f, map %.3f/%.3f, "
                              "labels and armies %.3f/%.3f, interface %.3f/%.3f ms (mean/p95); vsync %s",
                              label.c_str(), samples.size(), n, gpu_timer_->dropped(), gf.first, gf.second, go.first, go.second, gm.first, gm.second, ga.first, ga.second,
                              gi.first, gi.second, swap != 0 ? "on" : "off");
                std::cout << text << std::endl;
            } else {
                std::cout << "  bench " << label << " gpu: " << (gpu_timer_ && gpu_timer_->supported() ? "off (--no-gpu-timer)" : "timer queries not available") << ": CPU times only"
                          << std::endl;
            }
            if (gpu_timer_) gpu_timer_->set_enabled(gpu_was);
            continue;
        }
        if (command == "wait") {  // MS of real time, drawing frames: animations (the panel sliding) finish
            int ms = 0;
            if (!(words >> ms) || ms < 0) return fail_line("wait MS");
            const Uint64 until = SDL_GetTicks() + static_cast<Uint64>(ms);
            while (SDL_GetTicks() < until) {
                for (SDL_Event e; SDL_PollEvent(&e);)  // what the window reports (a new size, fullscreen) arrives as in the loop
                    if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || e.type == SDL_EVENT_WINDOW_RESIZED) handle(e);
                frame();
                SDL_Delay(5);
            }
            continue;
        }
        if (command == "province") {  // phase 2.6: the selected province and its panel (status), a province by id (select ID)
            std::string what;
            words >> what;
            frame();
            if (what == "select") {
                std::string id;
                words >> id;
                const world::ProvinceRecord* p = world_ ? world_->province(id) : nullptr;
                if (p == nullptr) return fail_line("province select: no province " + id);
                select_province(static_cast<std::uint32_t>(p - world_->provinces.data()), true);
                frame();
                frame();
            } else if (what != "status") {
                return fail_line("province status|select ID");
            }
            std::cout << "  province: ";
            if (!province_selected_) {
                std::cout << "none selected";
            } else {
                const game::ProvinceView& v = province_model(*province_selected_, panel_province_);
                std::cout << v.id << " (" << v.name << "), owner " << (v.owner.empty() ? std::string("-") : v.owner) << (v.occupied ? ", occupied by " + v.controller : std::string())
                          << (v.own ? ", own" : "") << (v.capital ? ", capital" : "") << "; facts " << v.territory.size() << "/" << v.economy.size() << "/" << v.military.size() << "/"
                          << v.geography.size() << ", neighbours " << v.neighbours.size() << ", seas " << v.seas.size();
            }
            std::cout << "; panel " << (province_panel_open_ ? "open" : "closed") << (ui_ && ui_->box("province") ? " drawn" : "") << "; national panel "
                      << (state_.open ? state_.owner : std::string("closed")) << "; journal " << (journal_open_ ? "open" : "closed") << "; layers provinces "
                      << (show_province_borders_ ? "on" : "off") << ", occupation " << (show_occupation_ ? "on" : "off") << "; selections " << map_selections_ << std::endl;
            continue;
        }
        if (command == "hud") {  // phase 2.5: what the chrome shows (status), the messages, a toast of the test harness
            std::string what;
            words >> what;
            frame();
            if (what == "status") {
                std::cout << "  hud: " << chrome_.width << "x" << chrome_.height << " logical, scale " << (ui_ ? ui_->scale() : 0.0f)
                          << (chrome_.compact ? ", compact" : "") << (chrome_.single_panel ? ", one side panel" : "") << "; identity " << hud_report_.identity
                          << "; indicators [";
                for (const std::string& s : hud_report_.inline_indicators) std::cout << s << "; ";
                std::cout << "] in Altro [";
                for (const std::string& s : hud_report_.overflow_indicators) std::cout << s << "; ";
                std::cout << "]; column [";
                for (const std::string& s : hud_report_.rail) std::cout << s << "; ";
                std::cout << "]; messages " << inbox_.unread() << " unread of " << inbox_.size() << (ui_ && ui_->menu_open("hud.messages") ? ", preview open" : "")
                          << "; toasts " << toasts_.visible().size() << " shown, " << toasts_.waiting().size() << " waiting";
                for (const ui::Toast& t : toasts_.visible())
                    std::cout << " [" << ui::ToastQueue::word(t.spec.severity) << (t.count > 1 ? " x" + std::to_string(t.count) : std::string()) << ": " << t.spec.text << "]";
                const geo::LonLat centre = projection_->inverse(camera_->center());
                std::cout << "; journal " << (journal_open_ ? "open" : "closed") << "; panel " << (state_.open ? state_.owner + " / " + card_tab_title_ : std::string("closed"))
                          << "; view " << centre.lon << "," << centre.lat << std::endl;
            } else if (what == "messages") {
                for (const game::Message* m : inbox_.recent(15))
                    std::cout << "  " << (m->read ? "read  " : "UNREAD") << " " << m->key << "  " << m->notice.text << "\n";
                std::cout << "  hud messages: " << inbox_.unread() << " unread of " << inbox_.size() << std::endl;
            } else if (what == "toast") {  // SEVERITY TEXT: the test harness's own toast (info|success|warning|error), for the component's pictures
                std::string severity, text;
                words >> severity;
                if (severity == "clear") {  // the harness closes them all (before a picture of the map)
                    toasts_.clear();
                    frame();
                    continue;
                }
                std::getline(words, text);
                if (!text.empty() && text.front() == ' ') text.erase(0, 1);
                const std::map<std::string, ui::ToastSeverity> by_name = {{"info", ui::ToastSeverity::Info}, {"success", ui::ToastSeverity::Success},
                                                                          {"warning", ui::ToastSeverity::Warning}, {"error", ui::ToastSeverity::Error}};
                const auto s = by_name.find(severity);
                if (s == by_name.end() || text.empty()) return fail_line("hud toast info|success|warning|error TEXT, or hud toast clear");
                toast(text, s->second, "messages", "apre i messaggi");
                frame();
            } else {
                return fail_line("hud status|messages|toast SEVERITY TEXT");
            }
            continue;
        }
        if (command == "ui") {  // interface components of phase 2.2b (ui_components.cpp): real events through handle()
            std::string what, arg;
            words >> what >> arg;
            if (!ui_) return fail_line("ui: the interface components are not loaded");
            auto send_key = [this](SDL_Keycode key, bool shift) {
                SDL_Event k{};
                k.type = SDL_EVENT_KEY_DOWN;
                k.key.key = key;
                k.key.down = true;
                k.key.mod = shift ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE;
                handle(k);
            };
            if (what == "scale") {  // P: the player's interface scale in percent (85-150), snapped to the steps of the tokens
                ui_scale_.set_user(static_cast<float>(std::atof(arg.c_str())) / 100.0f);
                frame();
                std::cout << "  ui scale: user " << ui_scale_.user() << ", display " << ui_scale_.display() << ", effective " << ui_scale_.effective() << std::endl;
            } else if (what == "components") {  // phase 2.7: the components are the only interface; the switch is gone
                return fail_line("ui components: removed in phase 2.7 (the national panel is drawn only with the components)");
            } else if (what == "click" || what == "try-click") {  // ID: the centre of the element as drawn in the last frame
                frame();
                float x = 0, y = 0;
                // Phase 2.8: a tab that went to the «Altri» menu of its bar is reached as the player would: the menu first.
                if (const std::size_t dot = arg.rfind('.'); !ui_element_centre(arg, x, y) && dot != std::string::npos && ui_element_centre(arg.substr(0, dot) + ".more", x, y)) {
                    for (const SDL_EventType type : {SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
                        SDL_Event b{};
                        b.type = type;
                        if (type == SDL_EVENT_MOUSE_MOTION) {
                            b.motion.x = x;
                            b.motion.y = y;
                        } else {
                            b.button.button = SDL_BUTTON_LEFT;
                            b.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                            b.button.x = x;
                            b.button.y = y;
                        }
                        handle(b);
                    }
                    frame();
                    frame();
                    std::cout << "  ui click " << arg << ": through the menu " << arg.substr(0, dot) << ".more" << std::endl;
                }
                if (!ui_element_centre(arg, x, y)) {
                    // try-click (phase 2.5): an element that is drawn only at some sizes («Altro» when the bar is full)
                    if (what == "try-click") {
                        std::cout << "  ui try-click " << arg << ": not drawn at this size" << std::endl;
                        continue;
                    }
                    return fail_line("ui click: no element " + arg);
                }
                SDL_Event m{};
                m.type = SDL_EVENT_MOUSE_MOTION;
                m.motion.x = x;
                m.motion.y = y;
                handle(m);
                for (const SDL_EventType type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
                    SDL_Event b{};
                    b.type = type;
                    b.button.button = SDL_BUTTON_LEFT;
                    b.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                    b.button.x = x;
                    b.button.y = y;
                    handle(b);
                }
                frame();
                frame();  // what the click changed (a tab, a page) is drawn in the next frame
                std::cout << "  ui click " << arg << " at " << x << ", " << y << ": panel "
                          << (state_.open ? state_.owner + " / " + card_tab_title_ : std::string("closed")) << ", log " << (sim_ ? sim_->state().log.size() : 0) << ", notice \"" << map_notice_ << "\""
                          << ", shell " << shell_.describe() << std::endl;
            } else if (what == "hover" || what == "drag") {  // ID [DX DY]: a real hover (tooltip) or a real drag from the element's centre
                frame();
                float x = 0, y = 0, dx = 0, dy = 0;
                if (!ui_element_centre(arg, x, y)) return fail_line("ui " + what + ": no element " + arg);
                auto move = [this](float mx, float my) {
                    SDL_Event m{};
                    m.type = SDL_EVENT_MOUSE_MOTION;
                    m.motion.x = mx;
                    m.motion.y = my;
                    handle(m);
                };
                auto button = [this](SDL_EventType type, float bx, float by) {
                    SDL_Event b{};
                    b.type = type;
                    b.button.button = SDL_BUTTON_LEFT;
                    b.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                    b.button.x = bx;
                    b.button.y = by;
                    handle(b);
                };
                move(x, y);
                if (what == "hover") {
                    const Uint64 until = SDL_GetTicks() + 500;  // the tooltip's delay is 0.35 s of real time
                    while (SDL_GetTicks() < until) {
                        frame();
                        SDL_Delay(5);
                    }
                    const auto tip = ui_->tooltip_shown();
                    std::cout << "  ui hover " << arg << ": " << (tip ? "tooltip \"" + tip->text + "\"" : std::string("no tooltip")) << std::endl;
                } else {
                    words >> dx >> dy;
                    button(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
                    frame();
                    for (int k = 1; k <= 10; ++k) {  // in steps, as a hand would
                        move(x + dx * static_cast<float>(k) / 10.0f, y + dy * static_cast<float>(k) / 10.0f);
                        frame();
                    }
                    button(SDL_EVENT_MOUSE_BUTTON_UP, x + dx, y + dy);
                    frame();
                    std::cout << "  ui drag " << arg << " by " << dx << ", " << dy << ": card width " << ui_->state("card").value << std::endl;
                }
            } else if (what == "focus-order") {  // phase 2.14: the Tab order of the last frame, with each element's window
                frame();
                std::cout << "  ui focus-order: " << ui_->focus().describe_order() << std::endl;
            } else if (what == "type") {  // phase 2.13: TEXT (the rest of the line) typed into the field with the focus, as the system sends it
                std::string text;
                std::getline(words, text);
                text = arg + text;  // the first word was read as the argument
                frame();
                SDL_Event e{};
                e.type = SDL_EVENT_TEXT_INPUT;
                e.text.text = text.c_str();
                handle(e);
                frame();
                std::cout << "  ui type \"" << text << "\": text input " << (ui_->text_input_active() ? "active" : "not active") << std::endl;
            } else if (what == "key") {  // a real key press through handle(): the components, the shell, the commands
                frame();
                const std::map<std::string, SDL_Keycode> keys = {
                    {"tab", SDLK_TAB}, {"shift-tab", SDLK_TAB}, {"enter", SDLK_RETURN}, {"space", SDLK_SPACE}, {"escape", SDLK_ESCAPE},
                    {"up", SDLK_UP},   {"down", SDLK_DOWN},     {"left", SDLK_LEFT},    {"right", SDLK_RIGHT}, {"f1", SDLK_F1},
                    {"f3", SDLK_F3},   {"f5", SDLK_F5},         {"f7", SDLK_F7},        {"f8", SDLK_F8},       {"f10", SDLK_F10},
                    {"e", SDLK_E},     {"3", SDLK_3},           {"4", SDLK_4},          {"5", SDLK_5},         {"6", SDLK_6},
                    {"m", SDLK_M},     {"j", SDLK_J},     {"l", SDLK_L},           {"pageup", SDLK_PAGEUP}, {"pagedown", SDLK_PAGEDOWN},
                    {"p", SDLK_P},     {"o", SDLK_O},     {"1", SDLK_1},           {"2", SDLK_2},          {"7", SDLK_7},         {"8", SDLK_8},
                    {"9", SDLK_9},     {"f9", SDLK_F9},   {"backspace", SDLK_BACKSPACE}, {"delete", SDLK_DELETE}, {"home", SDLK_HOME}, {"end", SDLK_END},
                    {"selectall", SDLK_A}, {"copy", SDLK_C}, {"paste", SDLK_V}};  // phase 2.14: home, end and the editing chords (with Ctrl)  // 1, 2, 7-9: the map modes (phase 2.9); f9, backspace, delete: phase 2.13
                const auto k = keys.find(arg);
                if (k == keys.end()) return fail_line("ui key tab|shift-tab|enter|space|escape|up|down|left|right|f1|f3|f5|f7|f8|f10|e|1|2|3|4|5|6|7|8|9|m|j|pageup|pagedown|p|o");
                if (arg == "selectall" || arg == "copy" || arg == "paste") {  // Ctrl+A, C, V
                    SDL_Event k2{};
                    k2.type = SDL_EVENT_KEY_DOWN;
                    k2.key.key = k->second;
                    k2.key.down = true;
                    k2.key.mod = SDL_KMOD_LCTRL;
                    handle(k2);
                } else {
                    send_key(k->second, arg == "shift-tab");
                }
                frame();
                std::cout << "  ui key " << arg << ": focus " << (ui_->focus().focused().empty() ? std::string("none") : ui_->focus().focused()) << ", messages "
                          << (ui_->menu_open("hud.messages") ? "open" : "closed") << ", journal " << (journal_open_ ? "open" : "closed") << ", clock "
                          << (clock_.paused() ? "paused" : "running") << " speed " << clock_.speed() << ", shell " << shell_.describe() << ", mode " << static_cast<int>(mode_) << ", F3 " << (show_debug_ ? "open" : "closed") << ", gallery "
                          << (mini_gallery_ ? "open" : "closed") << ", editor " << (editing() ? "open" : "closed") << std::endl;
            } else if (what == "panels") {
                // Phase 2.8: the surfaces migrated to the components, as drawn in the last frame (logical units) and what
                // they hold.
                frame();
                const float sc = ui_->scale();
                const auto box = [&](const char* name, const game::ScreenBox& b) {
                    std::cout << " " << name << " ";
                    if (b.x1 <= b.x0) std::cout << "-";
                    else std::cout << static_cast<int>(b.x0 / sc) << "," << static_cast<int>(b.y0 / sc) << " " << static_cast<int>((b.x1 - b.x0) / sc) << "x" << static_cast<int>((b.y1 - b.y0) / sc);
                    std::cout << ";";
                };
                std::cout << "  ui panels:";
                box("journal", journal_box_);
                box("army", army_box_);
                box("war", war_box_);
                box("legend", legend_box_);
                box("help", help_box_);
                box("debug", debug_box_);
                std::cout << " journal rows " << journal_cache_.rows.size() << " (" << game::message_filter_name(journal_filter_) << ", " << inbox_.size() << " messages, "
                          << inbox_.unread() << " unread); legend rows " << legend_rows_ << "; help items " << help_items_ << "; F3 lines " << debug_lines_ << "; viewport "
                          << static_cast<int>(ui_->viewport().w) << "x" << static_cast<int>(ui_->viewport().h) << std::endl;
                // Each surface stays inside the window.
                for (const game::ScreenBox& b : {journal_box_, army_box_, war_box_, legend_box_, help_box_, debug_box_})
                    if (b.x1 > b.x0 && (b.x0 < -0.5f || b.y0 < -0.5f || b.x1 > static_cast<float>(camera_->viewport_width()) + 0.5f ||
                                        b.y1 > static_cast<float>(camera_->viewport_height()) + 0.5f))
                        return fail_line("ui panels: a surface is outside the window");
            } else if (what == "wheel-on") {
                // Phase 2.8: N notches of the wheel (negative: down) over the centre of element ID, at any size.
                int notches = 0;
                words >> notches;
                frame();
                float x = 0, y = 0;
                if (!ui_element_centre(arg, x, y)) return fail_line("ui wheel-on: no element " + arg);
                SDL_Event m{};
                m.type = SDL_EVENT_MOUSE_MOTION;
                m.motion.x = x;
                m.motion.y = y;
                handle(m);
                for (int i = 0; i < std::abs(notches); ++i) {
                    SDL_Event wh{};
                    wh.type = SDL_EVENT_MOUSE_WHEEL;
                    wh.wheel.y = notches < 0 ? -1.0f : 1.0f;
                    wh.wheel.mouse_x = x;
                    wh.wheel.mouse_y = y;
                    handle(wh);
                    frame();
                }
                std::cout << "  ui wheel-on " << arg << ": " << notches << " notches, scroll " << ui_->state(arg).scroll << std::endl;
            } else if (what == "tab-to") {
                // Phase 2.8: real Tab presses until ID has the focus (the keyboard's way to it), at most 400.
                frame();
                int presses = 0;
                while (ui_->focus().focused() != arg && presses < 400) {
                    send_key(SDLK_TAB, false);
                    frame();
                    ++presses;
                }
                if (ui_->focus().focused() != arg) return fail_line("ui tab-to: " + arg + " not reached with Tab");
                std::cout << "  ui tab-to " << arg << ": " << presses << " presses of Tab" << std::endl;
            } else if (what == "focus") {
                // Phase 2.8: the element with the keyboard focus, whether it takes clicks (a disabled one does not), and
                // the tooltip shown with it.
                frame();
                frame();
                const std::string id = ui_->focus().focused();
                const ui::Hit* h = ui_->router().find(id);
                std::cout << "  ui focus: " << (id.empty() ? std::string("none") : id) << ", ring " << (ui_->focus().visible() ? "shown" : "hidden") << ", takes clicks "
                          << (h != nullptr && h->focusable ? "yes" : "no (disabled)");
                if (const auto tip = ui_->tooltip_shown()) {
                    std::string text = tip->text;
                    std::replace(text.begin(), text.end(), '\n', '|');
                    std::cout << ", tooltip at " << static_cast<int>(tip->rect.x) << "," << static_cast<int>(tip->rect.y) << ": " << text;
                } else {
                    std::cout << ", no tooltip";
                }
                std::cout << std::endl;
                if (!arg.empty() && id != arg) return fail_line("ui focus: expected " + arg + ", focus is " + (id.empty() ? std::string("none") : id));
            } else if (what == "probe-hud") {
                // Phase 2.5: a real wheel notch on every element of the chrome, and a real click on the empty parts of
                // the bar, the column and the minimap's surface: none may reach the map (no selection, no zoom).
                frame();
                std::vector<std::string> ids;
                for (const ui::Hit& h : ui_->router().areas())
                    if (h.id.starts_with("hud.") || h.id.starts_with("province") || h.id.starts_with("journal") || h.id.starts_with("army") || h.id.starts_with("war") ||
                        h.id.starts_with("legend") || h.id.starts_with("help") || h.id.starts_with("debug") || h.id.starts_with("lens"))  // phase 2.8-2.9: the migrated surfaces too
                        ids.push_back(h.id);
                int failures = 0, clicks = 0;
                int empty = 0;
                for (const std::string& id : ids) {
                    const ui::Hit* h = ui_->router().find(id);
                    if (h == nullptr) continue;
                    // Phase 2.8: an element registered out of a scroll area's view (in the Tab order, not drawn) has an
                    // empty area: it takes no mouse anywhere, there is no point of it to probe.
                    if (h->rect.w <= 0 || h->rect.h <= 0) {
                        ++empty;
                        continue;
                    }
                    const float sc = ui_->scale() / pixel_scale_;
                    const float x = (h->rect.x + h->rect.w * 0.5f) * sc, y = (h->rect.y + h->rect.h * 0.5f) * sc;
                    const std::uint64_t before = map_selections_;
                    const double ppu = camera_->pixels_per_unit();
                    SDL_Event wh{};
                    wh.type = SDL_EVENT_MOUSE_WHEEL;
                    wh.wheel.y = 1;
                    wh.wheel.mouse_x = x;
                    wh.wheel.mouse_y = y;
                    handle(wh);
                    // The surfaces themselves: a point where nothing else of the chrome is on top.
                    if (id == "hud.bar" || id == "hud.rail" || id == "hud.minimap" || id == "province" || id == "journal" || id == "army" || id == "war" || id == "help" || id == "lens" ||
                        id == "debug" || (id.rfind("legend.", 0) == 0 && id.find('.', 7) == std::string::npos)) {
                        bool done = false;
                        for (float fy = 0.1f; fy < 1.0f && !done; fy += 0.2f)
                            for (float fx = 0.05f; fx < 1.0f && !done; fx += 0.1f) {
                                const float lx = h->rect.x + h->rect.w * fx, ly = h->rect.y + h->rect.h * fy;
                                const ui::Hit* top = ui_->router().at(lx, ly);
                                if (top == nullptr || top->id != id) continue;
                                for (const SDL_EventType type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
                                    SDL_Event b{};
                                    b.type = type;
                                    b.button.button = SDL_BUTTON_LEFT;
                                    b.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                                    b.button.x = lx * sc;
                                    b.button.y = ly * sc;
                                    handle(b);
                                }
                                ++clicks;
                                done = true;
                            }
                    }
                    frame();
                    const bool ok = map_selections_ == before && camera_->pixels_per_unit() == ppu;
                    if (!ok) ++failures;
                    std::cout << "  probe " << id << ": " << (ok ? "kept by the interface" : "REACHED THE MAP") << std::endl;
                }
                std::cout << "  ui probe-hud: " << ids.size() << " elements, " << clicks << " surface clicks, " << failures << " reached the map; " << empty << " out of view (no area)" << std::endl;
                if (failures > 0) return fail_line("ui probe-hud: the map got an event of the HUD");
            } else if (what == "probe-native") {
                // Phase 2.4: every native surface of the HUD registered in the router this frame gets a real click
                // and a real wheel notch at its centre; neither may select on the map nor zoom it.
                frame();
                std::vector<std::string> ids;
                for (const ui::Hit& h : ui_->router().areas())
                    if (h.id.starts_with("native.")) ids.push_back(h.id);
                int failures = 0;
                for (const std::string& id : ids) {
                    const ui::Hit* h = ui_->router().find(id);
                    if (h == nullptr) continue;  // a click before closed it
                    const float x = (h->rect.x + h->rect.w * 0.5f) * ui_->scale() / pixel_scale_, y = (h->rect.y + h->rect.h * 0.5f) * ui_->scale() / pixel_scale_;
                    const std::uint64_t before = map_selections_;
                    const double ppu = camera_->pixels_per_unit();
                    SDL_Event m{};
                    m.type = SDL_EVENT_MOUSE_MOTION;
                    m.motion.x = x;
                    m.motion.y = y;
                    handle(m);
                    for (const SDL_EventType type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
                        SDL_Event b{};
                        b.type = type;
                        b.button.button = SDL_BUTTON_LEFT;
                        b.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                        b.button.x = x;
                        b.button.y = y;
                        handle(b);
                    }
                    SDL_Event wh{};
                    wh.type = SDL_EVENT_MOUSE_WHEEL;
                    wh.wheel.y = 1.0f;
                    wh.wheel.mouse_x = x;
                    wh.wheel.mouse_y = y;
                    handle(wh);
                    const bool selected = map_selections_ != before, zoomed = camera_->pixels_per_unit() != ppu;
                    failures += selected || zoomed ? 1 : 0;
                    std::cout << "  probe " << id << " at " << x << ", " << y << ": " << (selected ? "MAP SELECTED " : "") << (zoomed ? "MAP ZOOMED " : "")
                              << (selected || zoomed ? "" : "ok") << std::endl;
                    frame();
                }
                std::cout << "  ui probe-native: " << ids.size() << " surfaces, " << failures << " reached the map" << std::endl;
                if (failures > 0) return fail_line("ui probe-native: a click or the wheel went through to the map");
            } else if (what == "status") {
                frame();
                std::cout << "  ui: scale " << ui_->scale() << ", areas " << ui_->router().areas().size()
                          << ", focus " << (ui_->focus().focused().empty() ? std::string("none") : ui_->focus().focused()) << ", modal "
                          << (ui_->modal_open() ? "open" : "none") << ", font atlases " << ui_fonts_.atlas_count() << ", icons " << ui_icons_.size() << " ("
                          << ui_icons_.version() << ")" << std::endl;
            } else if (what == "audit") {  // every tab of the panel: the buttons drawn against the actions of the view model
                game::StateCard card;
                std::vector<std::string> titles;
                int tab = 0;
                frame();
                if (!prepare_state_card(card, titles, tab)) return fail_line("ui audit: no panel open");
                int total = 0, missing = 0, silent = 0;
                for (std::size_t i = 0; i < titles.size(); ++i) {
                    state_.tab = card_shown_.tab = static_cast<int>(i);
                    std::set<std::string> seen;
                    for (int step = 0; step < 400; ++step) {  // the whole page, a view at a time
                        ui_->state("card.page").scroll = static_cast<float>(step) * 200.0f;
                        frame();
                        frame();
                        for (const ui::Hit& h : ui_->router().areas())
                            if (h.id.rfind("card.action.", 0) == 0) seen.insert(h.id);
                        if (ui_->state("card.page").scroll < static_cast<float>(step) * 200.0f - 1.0f) break;  // the end of the page
                    }
                    ui_->state("card.page").scroll = 0;
                    const bool is_overview = card.is_state && i == 0;
                    const std::size_t expected = is_overview ? 0 : card.tabs[i - (card.is_state ? 1 : 0)].actions.size();
                    std::size_t disabled = 0, unexplained = 0;
                    if (!is_overview)
                        for (const game::CardAction& a : card.tabs[i - (card.is_state ? 1 : 0)].actions) {
                            disabled += a.enabled ? 0 : 1;
                            unexplained += !a.enabled && a.reason.empty() ? 1 : 0;
                        }
                    silent += static_cast<int>(unexplained);
                    total += static_cast<int>(expected);
                    missing += static_cast<int>(expected) - static_cast<int>(std::min(expected, seen.size()));
                    std::cout << "  tab " << i << " " << titles[i] << ": " << seen.size() << "/" << expected << " buttons (" << disabled
                              << " disabled, " << unexplained << " of them without a reason)" << std::endl;
                    if (!is_overview) {
                        const auto& acts = card.tabs[i - (card.is_state ? 1 : 0)].actions;
                        for (std::size_t k = 0; k < acts.size(); ++k)
                            std::cout << "    card.action." << k << " " << acts[k].id << (acts[k].enabled ? "" : " (spento: " + acts[k].reason + ")") << std::endl;
                    }
                }
                state_.tab = card_shown_.tab = tab;
                std::cout << "  ui audit: " << titles.size() << " tabs, " << total << " actions, " << missing << " missing, " << silent
                          << " disabled without a reason" << std::endl;
                if (missing > 0) return fail_line("ui audit: actions of the view model without a button");
                if (silent > 0) return fail_line("ui audit: disabled actions that do not say why");
            } else {
                return fail_line("ui components on|off | scale P | click ID | hover ID | drag ID DX DY | key K | probe-native | status | audit");
            }
            continue;
        }
        if (command == "journal") {  // key J: the campaign journal (sim/journal.hpp)
            std::string v;
            words >> v;
            journal_open_ = v != "off";
            continue;
        }
        if (command == "chronicle") {  // ED-3.7: the world chronicle as the panel shows it (key L), its filters, the map at a date
            std::string what;
            words >> what;
            if (!sim_) return fail_line("chronicle: no campaign");
            const sim::GameState& gs = sim_->state();
            std::string arg;
            words >> arg;
            ChronicleView& cv = chronicle_;
            const auto reset = [&] { cv.page = 0; cv.key.clear(); };
            if (what == "open") open_chronicle(arg);                       // chronicle open [TAG]
            else if (what == "province") open_chronicle({}, arg);          // chronicle province ID
            else if (what == "war") open_chronicle({}, {}, std::strtoull(arg.c_str(), nullptr, 10));
            else if (what == "treaty") open_chronicle({}, {}, 0, std::strtoull(arg.c_str(), nullptr, 10));
            else if (what == "episode") { cv.episode = std::strtoull(arg.c_str(), nullptr, 10); reset(); }
            else if (what == "close") chronicle_open_ = false;
            else if (what == "card") { chronicle_open_ = false; open_nation_panel(arg, "Stato"); }  // the "Stato" tab with its chronicle
            else if (what == "category") {                                 // chronicle category all|war|territory|...
                const auto& cats = sim::chronicle_categories();
                const auto it = std::find(cats.begin(), cats.end(), arg);
                cv.category = it == cats.end() ? 0 : static_cast<int>(it - cats.begin()) + 1;
                reset();
            } else if (what == "importance") { cv.importance = std::clamp(std::atoi(arg.c_str()), 0, 4); reset(); }
            else if (what == "provenance") { cv.provenance = std::clamp(std::atoi(arg.c_str()), 0, 6); reset(); }
            else if (what == "text") { cv.text = arg == "-" ? std::string() : arg; reset(); }
            else if (what == "span") { cv.span = std::clamp(std::atoi(arg.c_str()), 0, 4); reset(); }
            else if (what == "period") { cv.period_year = std::atoi(arg.c_str()); reset(); }
            else if (what == "order") { cv.newest_first = arg != "oldest"; reset(); }
            else if (what == "page") { cv.page = static_cast<std::size_t>(std::max(0, std::atoi(arg.c_str()))); cv.key.clear(); }
            else if (what == "select") cv.selected = std::strtoull(arg.c_str(), nullptr, 10);
            else if (what == "scope") {  // chronicle scope war|treaty|episode: the history of the event selected, as its buttons do
                const sim::ChronicleEvent* e = cv.selected ? sim::chronicle_event(gs, cv.selected) : nullptr;
                if (e == nullptr) return fail_line("chronicle scope: no event selected");
                if (arg == "war") cv.war = e->war;
                else if (arg == "treaty") cv.treaty = e->treaty;
                else cv.episode = e->episode ? e->episode : e->id;
                reset();
            }
            else if (what == "find") {                                     // chronicle find KIND: the latest event of that kind, selected
                cv.selected = 0;
                for (auto it = gs.chronicle.events.rbegin(); it != gs.chronicle.events.rend(); ++it)
                    if (it->kind == arg) { cv.selected = it->id; break; }
                if (cv.selected == 0) return fail_line("chronicle find: no event of kind " + arg);
            } else if (what == "map") show_past_map(arg == "event" && cv.selected ? sim::chronicle_event(gs, cv.selected)->day : std::atoi(arg.c_str()));
            else if (what == "mapbefore" && cv.selected) show_past_map(sim::chronicle_event(gs, cv.selected)->day - 1);  // the day before the event selected
            else if (what == "mapyear") show_past_map(sim::to_serial(sim::Date{std::atoi(arg.c_str()), 1, 1}));
            else if (what == "present") close_past_map();
            else if (what != "status") return fail_line("chronicle: unknown " + what);
            frame();
            frame();
            const sim::ChronicleEvent* sel = cv.selected ? sim::chronicle_event(gs, cv.selected) : nullptr;
            std::cout << "chronicle: " << (chronicle_open_ ? "open" : "closed") << (past_campaign_ ? ", past map " + sim::format_iso(sim::from_serial(past_day_)) : std::string(", present map")) << ", " << gs.chronicle.events.size() << " events, " << cv.total << " match, page " << cv.page + 1
                      << ", selected " << (sel ? std::to_string(sel->id) + " " + sel->kind + " \"" + sim::chronicle_title(gs, *sel) + "\"" : std::string("none"))
                      << (past_campaign_ ? ", map at " + sim::format_iso(sim::from_serial(past_day_)) : std::string()) << "\n";
            continue;
        }
        if (command == "territory") {  // ED-3.5, verification only: forced territorial changes through the simulation's own API
            std::string what;
            words >> what;
            if (!sim_) return fail_line("territory: no campaign");
            sim::GameState& gs = sim_->state();
            std::vector<std::string> rest;
            for (std::string x; words >> x;) rest.push_back(x);
            std::string done;
            if (what == "war" && rest.size() == 2) {  // territory war A B: a war between A and B (so that an occupation is sustained)
                gs.campaign.relations.push_back({"war", rest[0], rest[1], sim::format_iso(gs.date()), "game", "", "verifica del territorio (script)"});
                done = rest[0] + " at war with " + rest[1];
            } else if (what == "occupy" && rest.size() >= 2) {  // territory occupy BY P...: as sim/military records an occupation
                for (std::size_t i = 1; i < rest.size(); ++i) {
                    world::ProvinceState* p = gs.campaign.provinces.count(rest[i]) ? &gs.campaign.provinces.at(rest[i]) : nullptr;
                    if (!p) return fail_line("territory occupy: no province " + rest[i]);
                    const std::string before = p->controller;
                    p->controller = rest[0];
                    gs.taken_from[rest[i]] = p->owner;
                    sim::record_province_change(gs, rest[i], {gs.today, "controller", 0, 0, before, rest[0]});
                }
                gs.changes.owners = true;
                done = rest[0] + " occupies " + std::to_string(rest.size() - 1);
            } else if ((what == "cede" || what == "annex") && rest.size() >= 2) {  // territory cede TO P... | territory annex TAG INTO
                sim::TransferRequest q;
                if (what == "cede") {
                    q.to = rest[0];
                    q.provinces.assign(rest.begin() + 1, rest.end());
                    q.kind = "cession";
                } else {
                    q.to = rest[1];
                    for (const auto& [id, p] : gs.campaign.provinces)
                        if (p.owner == rest[0]) q.provinces.push_back(id);
                    q.kind = "annexation";
                }
                q.category = "diplomatic";
                q.cause = "verifica del territorio (script, scenario forzato)";
                q.treaty = "trattato di prova (script)";
                q.source = "developer";
                q.cession = sim::CessionMark::Record;
                const sim::TransferResult r = sim::transfer_provinces(gs, q);
                if (!r.ok) return fail_line("territory " + what + ": " + r.error);
                done = std::to_string(r.moved.size()) + " provinces to " + q.to;
            } else if (what == "claim" && rest.size() >= 3) {  // territory claim TAG P REASON...
                std::string reason;
                for (std::size_t i = 2; i < rest.size(); ++i) reason += (i > 2 ? " " : "") + rest[i];
                const sim::ClaimResult r = sim::add_claim(gs, rest[0], rest[1], "developer", reason);
                if (!r.ok) return fail_line("territory claim: " + r.error);
                done = rest[0] + " claims " + rest[1];
            } else if (what == "show" && rest.size() == 1) {  // territory show TAG: the national panel on «Territorio»
                const std::string tag = rest[0] == "last" && !gs.territory.events.empty() ? gs.territory.events.back().recipient : rest[0];  // last: the latest recipient
                open_nation_panel(tag, "Territorio");
                frame();
                frame();
                done = "panel of " + tag;
            } else if (what == "print" && rest.size() == 1) {  // territory print TAG: the summary, the shape and the last events
                const sim::TerritorySummary sum = sim::territory_summary(gs, rest[0]);
                std::cout << "  " << rest[0] << ": owned " << sum.owned << ", held by others " << sum.held_by_others << ", holding " << sum.holding_of_others
                          << ", claims " << sum.claimed << ", claimed " << sum.claimed_on_it;
                if (const auto id = gs.identities.find(rest[0]); id != gs.identities.end())
                    std::cout << ", landless since " << (id->second.landless_since != 0 ? sim::format_iso(sim::from_serial(id->second.landless_since)) : std::string("-"))
                              << ", dissolved " << (id->second.dissolved != 0 ? "yes" : "no");
                std::cout << "\n";
                if (world_) {
                    const sim::TerritoryShape sh = sim::territory_shape(gs, *world_, rest[0]);
                    std::cout << "  parts " << sh.parts.size() << ", exclaves " << sh.exclaves << ", enclaves " << sh.enclaves << "\n";
                }
                for (const sim::TerritorialEvent* e : sim::territorial_events_of_state(gs, rest[0], 6))
                    std::cout << "  event " << e->id << " " << sim::format_iso(sim::from_serial(e->day)) << " " << e->kind << " (" << e->category << ") " << e->changes.size()
                              << " provinces, capital " << e->capital_before << " -> " << e->capital_after << "\n";
                done = "printed";
            } else {
                return fail_line("territory war A B | occupy BY P... | cede TO P... | annex TAG INTO | claim TAG P REASON | show TAG | print TAG");
            }
            ++card_revision_;
            // Changed outside an advance (here or by another script command): the map follows now, as apply_report does after one.
            if (mode_ == render::MapMode::Political) apply_mode(mode_);
            std::cout << "  territory " << what << ": " << done << std::endl;
            continue;
        }
        if (command == "diplomacy") {  // ED-3.6, verification only: forced diplomatic situations through the simulation's own API
            std::string what;
            words >> what;
            if (!sim_ || !diplomacy_rules_ || !military_rules_) return fail_line("diplomacy: no campaign or rules");
            sim::GameState& gs = sim_->state();
            const sim::DiplomacyRules& dr = *diplomacy_rules_;
            std::vector<std::string> rest;
            for (std::string x; words >> x;) rest.push_back(x);
            std::string done;
            sim::ActionResult r{true, {}};
            const int access_months = dr.treaties.access_months.empty() ? 60 : dr.treaties.access_months.front();
            if (what == "alliance" && rest.size() == 2) {  // diplomacy alliance A B: the relation and its treaty
                sim::form_alliance(gs, rest[0], rest[1], "verifica della diplomazia (script, scenario forzato)");
                done = rest[0] + " allied with " + rest[1];
            } else if (what == "pact" && rest.size() == 3) {  // diplomacy pact A B MONTHS
                sim::Treaty x;
                x.type = "non_aggression";
                x.a = rest[0];
                x.b = rest[1];
                x.until = gs.today + std::stoi(rest[2]) * 365 / 12;
                x.cause = "verifica della diplomazia (script, scenario forzato)";
                done = "treaty " + std::to_string(sim::sign_treaty(gs, std::move(x)));
            } else if (what == "access" && rest.size() == 2) {  // diplomacy access GRANTOR GRANTEE
                r = sim::grant_access(gs, dr, rest[0], rest[1], access_months);
                done = rest[0] + " grants access to " + rest[1];
            } else if (what == "revoke" && rest.size() == 2) {  // diplomacy revoke GRANTOR GRANTEE: a violation
                r = sim::revoke_access(gs, dr, rest[0], rest[1]);
                done = rest[0] + " revokes " + rest[1];
            } else if (what == "guarantee" && rest.size() == 2) {  // diplomacy guarantee GUARANTOR GUARANTEED (signed, forced)
                sim::Treaty x;
                x.type = "guarantee";
                x.a = rest[0];
                x.b = rest[1];
                x.until = gs.today + dr.treaties.guarantee_months * 365 / 12;
                x.cause = "verifica della diplomazia (script, scenario forzato)";
                done = "treaty " + std::to_string(sim::sign_treaty(gs, std::move(x)));
            } else if (what == "war" && rest.size() == 2) {  // diplomacy war A B: declare_war_on (allies and guarantors answer)
                r = sim::declare_war_on(gs, dr, *military_rules_, rest[0], rest[1]);
                done = rest[0] + " declares war on " + rest[1];
            } else if (what == "breakwar" && rest.size() == 2) {  // diplomacy breakwar A B: a war against a pact (a violation)
                r = sim::declare_war_breaking(gs, dr, *military_rules_, rest[0], rest[1]);
                done = rest[0] + " breaks the pact with " + rest[1];
            } else if (what == "unally" && rest.size() == 2) {  // diplomacy unally A B: break_alliance (a violation when B is at war)
                r = sim::break_alliance(gs, dr, rest[0], rest[1]);
                done = rest[0] + " leaves " + rest[1];
            } else if (what == "withdraw" && rest.size() == 2) {  // diplomacy withdraw BY OF: recognition withdrawn
                r = sim::withdraw_recognition(gs, dr, rest[0], rest[1]);
                done = rest[0] + " no longer recognises " + rest[1];
            } else if (what == "request" && rest.size() == 2) {  // diplomacy request ASKER BY: a request of recognition (a proposal to the player)
                r = sim::request_recognition(gs, dr, movement_graph_.get(), rest[0], rest[1]);
                done = rest[0] + " asks " + rest[1];
            } else if (what == "peace" && rest.size() >= 2) {  // diplomacy peace WINNER LOSER P...: a treaty ceding P... (occupied first)
                std::vector<sim::PeaceClause> clauses;
                for (std::size_t i = 2; i < rest.size(); ++i) {
                    world::ProvinceState* p = gs.campaign.provinces.count(rest[i]) ? &gs.campaign.provinces.at(rest[i]) : nullptr;
                    if (!p) return fail_line("diplomacy peace: no province " + rest[i]);
                    const std::string before = p->controller;
                    p->controller = rest[0];
                    gs.taken_from[rest[i]] = p->owner;
                    sim::record_province_change(gs, rest[i], {gs.today, "controller", 0, 0, before, rest[0]});
                    clauses.push_back({"cede_province", rest[i], rest[0]});
                }
                if (clauses.empty()) clauses.push_back({"status_quo"});
                r = sim::apply_treaty(gs, *military_rules_, rest[0], rest[1], clauses);
                done = "peace between " + rest[0] + " and " + rest[1];
            } else if (what == "show" && (rest.size() == 1 || rest.size() == 2)) {  // diplomacy show TAG [TAB]: the national panel on a tab
                open_nation_panel(rest[0], rest.size() == 2 ? (rest[1] == "trattati" ? "Trattati" : "Diplomazia") : "Diplomazia");
                frame();
                frame();
                done = "panel of " + rest[0];
            } else if (what == "print" && rest.size() == 1) {  // diplomacy print TAG: treaties, violations, recognition records
                for (const sim::Treaty* x : sim::treaties_of_state(gs, rest[0], true))
                    std::cout << "  treaty " << x->id << " " << x->type << " " << x->a << "-" << x->b << " " << x->status << " source " << x->source << " clauses " << x->clauses.size()
                              << (x->end_reason.empty() ? "" : " (" + x->end_reason + ")") << "\n";
                for (const sim::TreatyViolation* v : sim::violations_of(gs, rest[0], 8))
                    std::cout << "  violation " << v->id << " " << v->treaty_type << ":" << v->clause << " by " << v->by << " against " << v->against << "\n";
                for (const sim::RecognitionRecord* x : sim::recognition_records(gs, rest[0], 8))
                    std::cout << "  recognition " << x->id << " " << x->by << " " << x->kind << " " << x->of << "\n";
                std::cout << "  invariants " << sim::check_invariants(gs).size() << "\n";
                done = "printed";
            } else {
                return fail_line("diplomacy alliance A B | pact A B MONTHS | access G T | revoke G T | guarantee G T | war A B | breakwar A B | unally A B | withdraw BY OF | request ASKER BY | peace W L P... | show TAG [trattati] | print TAG");
            }
            if (!r.ok) return fail_line("diplomacy " + what + ": " + r.reason);
            ++card_revision_;
            if (mode_ == render::MapMode::Political) apply_mode(mode_);
            std::cout << "  diplomacy " << what << ": " << done << std::endl;
            continue;
        }
        if (command == "heraldry") {  // phase 2.9: "inventory FILE": every nation's symbols as the game loads them
            std::string what, file;
            words >> what >> file;
            if (what != "inventory" && sim_ && engine_.heraldry) {
                // ED-3.4, verification only: real political events through the simulation's own functions, so that the
                // heraldry reacts as in play (the next "advance 1" runs its daily system). "last" = the last state born here.
                static std::string last;
                sim::GameState& gs = sim_->state();
                const sim::StateContext sc{engine_.states ? &*engine_.states : nullptr, engine_.statehood.get(), engine_.politics ? &*engine_.politics : nullptr,
                                           engine_.dynasty.get(), engine_.economy ? &*engine_.economy : nullptr, engine_.military ? &*engine_.military : nullptr,
                                           movement_graph_.get(), engine_.rebellion ? &*engine_.rebellion : nullptr, engine_.diplomacy ? &*engine_.diplomacy : nullptr};
                const auto tag_of = [&](const std::string& t) { return t == "last" ? last : t; };
                std::string done;
                if (what == "show") {  // heraldry show TAG: the national panel on its «Simbolo» tab
                    open_nation_panel(tag_of(file), "Simbolo");
                    frame();
                    frame();
                    done = "panel of " + tag_of(file);
                } else if (what == "regime") {  // heraldry regime TAG REGIME
                    std::string regime;
                    words >> regime;
                    if (!engine_.politics || !engine_.dynasty) return fail_line("heraldry regime: no politics rules");
                    sim::change_regime(gs, *engine_.politics, *engine_.dynasty, tag_of(file), regime, "verifica dell'araldica (script)");
                    done = tag_of(file) + " -> " + regime;
                } else if (what == "secede") {  // heraldry secede FROM N leader|none
                    std::size_t n = 2;
                    std::string leader;
                    words >> n >> leader;
                    const world::Nation* from = gs.campaign.nation(file);
                    if (!from || !movement_graph_) return fail_line("heraldry secede: no state " + file);
                    std::set<std::string> taken;  // connected provinces of FROM, not its capital
                    std::vector<std::string> ps;
                    for (const auto& [id, p] : gs.campaign.provinces) {
                        if (p.owner != file || id == from->capital || movement_graph_->index(id) < 0) continue;
                        ps = {id};
                        taken = {id};
                        for (std::size_t i = 0; i < ps.size() && ps.size() < n; ++i)
                            for (const int v : movement_graph_->neighbours(movement_graph_->index(ps[i]))) {
                                const std::string x = movement_graph_->id(v);
                                const world::ProvinceState* xs = gs.campaign.state(x);
                                if (ps.size() < n && !taken.count(x) && xs && xs->owner == file && x != from->capital) ps.push_back(x), taken.insert(x);
                            }
                        if (ps.size() == n) break;
                    }
                    if (ps.size() != n) return fail_line("heraldry secede: no connected provinces");
                    std::uint64_t head = 0;
                    if (leader == "leader") {
                        std::set<std::uint64_t> rulers;
                        for (const auto& [t, c] : gs.courts) rulers.insert(c.ruler);
                        for (const auto& [id, ch] : gs.characters)
                            if (ch.alive() && ch.nation == file && !rulers.count(id) && !ch.dynasty.empty()) {
                                head = id;
                                break;
                            }
                    }
                    sim::FoundingRequest q;
                    q.from = file;
                    q.provinces = ps;
                    q.origin = "secession";
                    q.source = "agreement";
                    q.cause = "verifica dell'araldica (script)";
                    q.leader = head;
                    q.continuity = "new";
                    q.recognized_by_predecessor = true;
                    const sim::ChangeResult r = sim::found_state(gs, sc, q);
                    if (!r.ok) return fail_line("heraldry secede: " + r.reason);
                    last = r.tag;
                    done = "founded " + r.tag;
                } else if (what == "restore") {  // heraldry restore TAG INTO: TAG annexed by INTO, dissolved, then restored
                    std::string into;
                    words >> into;
                    std::vector<std::string> land;
                    for (const auto& [id, p] : gs.campaign.provinces)
                        if (p.owner == file) land.push_back(id);
                    sim::TransferRequest tq;  // ED-3.5: through the one transfer of sovereignty
                    tq.provinces = land;
                    tq.to = into;
                    tq.kind = "annexation";
                    tq.category = "administrative";
                    tq.cause = "verifica dell'araldica (script)";
                    tq.source = "developer";
                    if (!land.empty() && !sim::transfer_provinces(gs, tq).ok) return fail_line("heraldry restore: cannot annex " + file);
                    if (!sim::dissolve_state(gs, file, {"verifica dell'araldica (script)", "dissolution", {into}, {}, {}}).ok) return fail_line("heraldry restore: cannot dissolve " + file);
                    sim::heraldry_update(gs, *engine_.heraldry, engine_.statehood.get());
                    gs.today += 30;
                    const sim::ChangeResult r = sim::restore_state(gs, sc, file, into, land, "verifica dell'araldica (script)", "agreement");
                    if (!r.ok) return fail_line("heraldry restore: " + r.reason);
                    last = r.tag;
                    done = "restored " + file + " as " + r.tag;
                } else if (what == "succession") {  // heraldry succession TAG: a ruler of another house takes the throne
                    const std::string tag = tag_of(file);
                    const auto court = gs.courts.find(tag);
                    if (court == gs.courts.end()) return fail_line("heraldry succession: no court of " + tag);
                    const auto ruler = gs.characters.find(court->second.ruler);
                    const std::string before = ruler == gs.characters.end() ? std::string() : ruler->second.dynasty;
                    std::uint64_t other = 0;
                    for (const auto& [id, ch] : gs.characters)
                        if (!other && ch.alive() && !ch.dynasty.empty() && ch.dynasty != before) other = id;
                    if (!other) return fail_line("heraldry succession: no other house");
                    sim::PoliticalEvent e;
                    e.state = tag;
                    e.kind = "succession";
                    e.ruler_before = court->second.ruler;
                    e.ruler_after = other;
                    e.dynasty_before = before;
                    e.dynasty_after = gs.characters.at(other).dynasty;
                    court->second.ruler = other;
                    sim::record_political_event(gs, e);
                    done = tag + ": house " + before + " -> " + e.dynasty_after;
                } else {
                    return fail_line("heraldry inventory FILE | show TAG | regime TAG REGIME | secede FROM N leader|none | restore TAG INTO | succession TAG");
                }
                ++card_revision_;
                std::cout << "  heraldry " << what << ": " << done << std::endl;
                continue;
            }
            if (what != "inventory" || file.empty()) return fail_line("heraldry inventory FILE");
            if (!campaign_) return fail_line("heraldry: no campaign");
            std::set<std::string> at_war, in_battle;
            for (const world::Relation& r : campaign_->relations)
                if (r.type == "war") at_war.insert(r.a), at_war.insert(r.b);
            if (sim_)
                for (const auto& [id, b] : sim_->state().battles) in_battle.insert(b.attacker), in_battle.insert(b.defender);
            if (sim_)
                for (const auto& [province, o] : sim_->state().occupations)
                    if (o.fortified) {
                        in_battle.insert(o.tag);
                        if (const world::ProvinceState* ps = campaign_->state(province)) in_battle.insert(ps->controller.empty() ? ps->owner : ps->controller);
                    }
            std::ofstream out(file, std::ios::binary);
            if (!out) return fail_line("heraldry inventory: cannot write " + file);
            out << "tag,entity,name,coat_of_arms,flag,other,shown,shown_kind,shown_file,file_exists,loaded,fallback,at_war_1444,in_battle_or_siege,source,license\n";
            const auto csv = [](std::string v) {
                for (char& ch : v)
                    if (ch == '"') ch = '\'';
                return "\"" + v + "\"";
            };
            int shown = 0, loaded = 0, failed = 0, war_missing = 0, war_total = 0, provisional = 0, no_visual = 0;
            std::set<std::string> files;
            for (const world::Nation& n : campaign_->nations) {
                const heraldry::Record* rec = heraldry_ ? heraldry_->find(n.entity_id) : nullptr;
                int arms = 0, flags = 0, other = 0;
                if (rec)
                    for (const heraldry::Symbol& sy : rec->symbols) {
                        if (sy.kind == heraldry::Kind::CoatOfArms) ++arms;
                        else if (sy.kind == heraldry::Kind::Flag) ++flags;
                        else ++other;
                    }
                const game::CardSymbol& cs = state_symbols_[n.tag];
                const heraldry::Symbol* primary = rec ? heraldry::primary_symbol(*rec) : nullptr;
                const bool exists = cs.present && std::filesystem::exists(options_.root / cs.file);
                const EmblemTexture* tex = cs.present ? emblem_texture(cs.file, true) : nullptr;
                const bool ok = tex != nullptr && tex->texture != 0;
                shown += cs.present ? 1 : 0;
                loaded += ok ? 1 : 0;
                failed += cs.present && !ok ? 1 : 0;
                // Phase 2.12.1: what the interface shows for it: the symbol, or the provisional mark; never nothing.
                bool is_provisional = false;
                const EmblemTexture* mark = state_mark(n.tag, true, &is_provisional);
                provisional += mark != nullptr && is_provisional ? 1 : 0;
                no_visual += mark == nullptr || mark->texture == 0 ? 1 : 0;
                if (cs.present) files.insert(cs.file);
                const bool war = at_war.contains(n.tag);
                war_total += war ? 1 : 0;
                war_missing += war && !cs.present ? 1 : 0;
                out << n.tag << "," << n.entity_id << "," << csv(n.name) << "," << arms << "," << flags << "," << other << "," << (cs.present ? "yes" : "no") << ","
                    << (primary ? std::string(heraldry::label_it(primary->kind)) : std::string()) << "," << cs.file << "," << (exists ? "yes" : (cs.present ? "NO" : "")) << ","
                    << (cs.present ? (ok ? "yes" : "FAILED") : "") << "," << (ok ? "" : (is_provisional && mark ? "insegna provvisoria (colore della mappa)" : "NESSUNA")) << "," << (war ? "yes" : "") << ","
                    << (in_battle.contains(n.tag) ? "yes" : "") << "," << csv(primary ? primary->source.commons_title : std::string()) << ","
                    << csv(primary ? primary->source.license : (rec ? rec->missing_reason : std::string("nessuna voce nel registro"))) << "\n";
            }
            std::cout << "  heraldry inventory: " << campaign_->nations.size() << " nations, " << shown << " with a symbol shown, " << loaded << " loaded as textures, " << failed
                      << " failed, " << files.size() << " distinct files, " << emblem_textures_.size() << " textures in the cache; at war in 1444: " << war_total << ", of them "
                      << war_missing << " without a symbol; provisional marks " << provisional << ", nations with nothing to show " << no_visual << " -> " << file << std::endl;
            if (failed > 0) return fail_line("heraldry inventory: a symbol failed to load");
            if (no_visual > 0) return fail_line("heraldry inventory: a nation has neither a symbol nor a provisional mark");
            continue;
        }
        if (command == "lens") {  // phase 2.9: the map mode as the game, the selector and the legend see it
            frame();
            std::string active = "none";
            if (ui_)
                for (const ui::Hit& h : ui_->router().areas())
                    if (h.id.starts_with("lens.map.mode.")) active = active == "none" ? h.id.substr(5) : active + "," + h.id.substr(5);
            const float sc = ui_ ? ui_->scale() : 1.0f;
            static const char* const kModes[] = {"fisica", "politica", "province", "revisione", "diagnostica", "mari", "economia", "religione", "evoluzione"};
            const auto mi = static_cast<std::size_t>(mode_);
            std::cout << "  lens: mode " << (mi < std::size(kModes) ? kModes[mi] : "?") << " (" << static_cast<int>(mode_) << "), legend " << (legend_box_.x1 > legend_box_.x0 ? (thematic_ ? thematic_->title : std::string("politica")) : std::string("none"))
                      << ", selector " << static_cast<int>(lens_box_.x0 / sc) << "," << static_cast<int>(lens_box_.y0 / sc) << " " << static_cast<int>((lens_box_.x1 - lens_box_.x0) / sc) << "x"
                      << static_cast<int>((lens_box_.y1 - lens_box_.y0) / sc) << ", buttons " << active << std::endl;
            std::string want;
            words >> want;
            if (!want.empty() && want != std::to_string(static_cast<int>(mode_))) return fail_line("lens: expected mode " + want);
            continue;
        }
        if (command == "war") {  // phase 2.8: what a click on a battle or siege marker selects (war_click), and the wars
            std::string what, arg;
            words >> what >> arg;
            if (!sim_ || !military_rules_) return fail_line("war: no campaign");
            const sim::GameState& st = sim_->state();
            if (what == "list") {
                for (const auto& [id, b] : st.battles) std::cout << "  battle " << id << " in " << b.province << ": " << b.attacker << " against " << b.defender << "\n";
                for (const auto& [province, o] : st.occupations)
                    if (o.fortified) std::cout << "  siege of " << province << " by " << o.tag << ", " << o.progress / 10 << "%\n";
                for (const game::WarFront& f : game::war_fronts(st, *military_rules_, st.player))
                    std::cout << "  war of " << st.player << " with " << f.enemy << ": " << (f.recorded ? f.goal : std::string("no record")) << ", score " << f.score << ", occupies "
                              << f.we_occupy << ", occupied " << f.they_occupy << "\n";
                std::cout << std::flush;
            } else if (what == "battle" || what == "siege" || what == "first") {
                selected_battle_ = 0;
                selected_siege_.clear();
                if (what == "battle") selected_battle_ = arg.empty() ? (st.battles.empty() ? 0 : st.battles.begin()->first) : std::stoull(arg);
                if (what == "siege") {
                    selected_siege_ = arg;
                    if (arg.empty())
                        for (const auto& [province, o] : st.occupations)
                            if (o.fortified) {
                                selected_siege_ = province;
                                break;
                            }
                }
                if (what == "first") {
                    if (!st.battles.empty()) selected_battle_ = st.battles.begin()->first;
                    else
                        for (const auto& [province, o] : st.occupations)
                            if (o.fortified) {
                                selected_siege_ = province;
                                break;
                            }
                }
                frame();
                std::cout << "  war: battle " << selected_battle_ << ", siege " << (selected_siege_.empty() ? std::string("none") : selected_siege_) << "; panel "
                          << (war_box_.x1 > war_box_.x0 ? "drawn" : "not drawn") << std::endl;
                if (selected_battle_ == 0 && selected_siege_.empty()) std::cout << "  war: no battle or siege under way" << std::endl;
            } else if (what == "none") {
                selected_battle_ = 0;
                selected_siege_.clear();
            } else {
                return fail_line("war list|battle [ID]|siege [PROVINCE]|first|none");
            }
            continue;
        }
        if (command == "army") {  // armies (docs/military.md): the same calls as the mouse and the keys
            std::string what, arg;
            words >> what >> arg;
            if (!sim_ || !military_rules_ || !movement_graph_) return fail_line("army needs a campaign and data/rules/military.json");
            auto& armies = sim_->state().armies;
            if (what == "select") {  // ID, or "last": the most recently raised; "own" (phase 2.8): the first of the state played
                if (arg == "own") {
                    selected_army_ = 0;
                    for (const auto& [id, a] : armies)
                        if (a.owner == sim_->state().player) {
                            selected_army_ = id;
                            break;
                        }
                } else {
                    selected_army_ = arg == "last" ? (armies.empty() ? 0 : armies.rbegin()->first) : std::stoull(arg);
                }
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
            } else if (what == "stop" || what == "pace" || what == "quarters" || what == "prepare_cold" || what == "prepare_heat" || what == "prepare_food" || what == "disband" || what == "split" || what == "merge" || what == "commander") {  // the panel buttons
                const bool ok = run_army_action(what);
                std::cout << "  " << (ok ? "ok: " + sim_->state().log.back().text : std::string("refused")) << "\n";
            } else if (what == "layout") {  // P1: [on|off] the map's layout (off: as before P1, for comparisons); alone, what the last frame drew
                if (arg == "on" || arg == "off") {
                    legibility_ = arg == "on";
                    std::cout << "  layout " << arg << std::endl;
                } else {
                    frame();
                    const LegibilityStats& s = legibility_stats_;
                    std::cout << "  layout " << (legibility_ ? "on" : "off") << ", ppd " << camera_->pixels_per_unit() / pixel_scale_ << ": armies in view " << s.armies
                              << ", drawn " << s.drawn << ", groups " << s.groups << " (" << s.grouped << " armies), touching a state name " << s.label_hits_before
                              << " in place / " << s.label_hits_after << " as drawn, scaled " << s.scaled << ", moved " << s.moved << ", compact " << s.compact << ", unresolved " << s.unresolved
                              << "; sieges " << s.camps << ": scenes " << s.camps_full << " (moved " << s.camps_moved << ", scaled " << s.camps_scaled << "), compact "
                              << s.camps_fallback << ", touching a name " << s.camp_hits_before << " in place / " << s.camp_hits_after << " as drawn; layout " << s.ms
                              << " ms, hash " << std::hex << s.hash << std::dec << '\n';
                    for (const std::string& l : s.camp_lines) std::cout << "    siege " << l << '\n';
                    std::cout << std::flush;
                }
            } else if (what == "click-group") {  // P1: a click on the first group drawn as one, as the mouse does
                frame();
                bool done = false;
                for (const auto& [box, id] : army_boxes_) {
                    const auto g = army_group_ids_.find(id);
                    if (g == army_group_ids_.end() || g->second.size() < 2) continue;
                    // Only where the group is on top: the click takes the box drawn last (army_click).
                    const float cx = (box.x0 + box.x1) * 0.5f, cy = (box.y0 + box.y1) * 0.5f;
                    std::uint64_t top = 0;
                    for (auto it = army_boxes_.rbegin(); it != army_boxes_.rend(); ++it)
                        if (cx >= it->first.x0 && cx <= it->first.x1 && cy >= it->first.y0 && cy <= it->first.y1) {
                            top = it->second;
                            break;
                        }
                    if (top != id) continue;
                    army_click(cx / pixel_scale_, cy / pixel_scale_);
                    std::cout << "  clicked group of " << selected_group_.size() << ", selected " << selected_army_ << ":";
                    for (const std::uint64_t m : selected_group_) std::cout << " " << m;
                    std::cout << std::endl;
                    done = true;
                    break;
                }
                if (!done) return fail_line("army click-group: no group drawn as one in view");
            } else if (what == "pick") {  // P1: N-th army of the group listed in the panel (the "Seleziona" button)
                const std::size_t n = arg.empty() ? 0 : std::stoul(arg);
                if (n >= selected_group_.size()) return fail_line("army pick: no army " + arg + " in the group");
                selected_army_ = selected_group_[n];
                clear_route_preview();
                std::cout << "  picked " << selected_army_ << " of the group" << std::endl;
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
                return fail_line("army select|route|confirm|stop|disband|split|merge|commander|where|layout|click-group|pick");
            }
            continue;
        }
        if (command == "action") {  // a button of the state card (docs/economy.md)
            std::string id;
            words >> id;
            if (!sim_ || !economy_rules_) return fail_line("action needs a campaign");
            ++card_revision_;  // phase 2.9: the national panel's model is built again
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
        // Phase 4.4: "play N" runs N days one at a time through the safe point of the main loop (autosaves included, written
        // on their thread while the days go on; the last one waited for at the end). "crash" ends the process at once,
        // without the regular close (no marker update, no wait): a killed process, not a power cut. "expect-recovery
        // offer|none" and "autosave-status" read what the start found and what the autosaves did.
        if (command == "play") {
            int days = 0;
            if (!(words >> days) || days < 0 || !sim_) return fail_line("play N (needs a campaign)");
            for (int d = 0; d < days; ++d) {
                const std::size_t log_from = sim_->state().log.size();
                apply_report(sim_->run(1));
                queue_notices(log_from);
                maybe_autosave();
                poll_write_job();
            }
            poll_write_job(true);
            std::cout << "  played " << days << " days, now " << sim::format_iso(sim_->state().date()) << std::endl;
            continue;
        }
        if (command == "crash") {
            std::cout << "  crash: the process ends now (std::_Exit), nothing is closed" << std::endl;
            std::_Exit(3);
        }
        if (command == "expect-recovery") {
            std::string want;
            words >> want;
            poll_recovery();
            const bool offer = recovery_ && recovery_->offer;
            if ((want == "offer") != offer) return fail_line("expect-recovery " + want + ": " + (offer ? "an offer" : "no offer"));
            std::cout << "  expect-recovery ok: " << (offer ? game::utf8_path(recovery_->offer->file.filename()) + (recovery_->offer->fell_back ? " (fell back)" : "") : want)
                      << (menu_notice_.empty() ? "" : " | " + menu_notice_) << std::endl;
            continue;
        }
        if (command == "campaign") {  // phase 4.8: status | mark | expect same|new | expect-name TEXT | expect-status STATUS
            static std::string marked;
            std::string what;
            words >> what;
            const sim::CampaignIdentity& c = campaign_identity_;
            if (what == "status") {
                const auto& o = c.origin;
                std::cout << "  campaign " << (c.id.empty() ? "-" : c.id) << " \"" << c.name << "\" [" << game::campaign_status_label(c.status) << "] origin "
                          << o.scenario << " v" << o.scenario_version << " sha " << (o.scenario_sha256.empty() ? "-" : o.scenario_sha256.substr(0, 12)) << " start "
                          << o.start_date << " nation " << (o.nation.empty() ? "-" : o.nation) << " \"" << o.nation_name << "\" seed "
                          << (o.seed ? std::to_string(*o.seed) : std::string("-")) << " created " << (c.created_at.empty() ? "-" : c.created_at) << " | now "
                          << (sim_ ? sim_->state().player + " " + sim::format_iso(sim_->state().date()) : std::string("-")) << ", saves "
                          << game::saves_of_campaign(saves_, c.id) << std::endl;
            } else if (what == "mark") {
                marked = c.id;
                std::cout << "  campaign marked " << marked << std::endl;
            } else if (what == "expect") {
                std::string want;
                words >> want;
                const bool same = !c.id.empty() && c.id == marked;
                if ((want == "same") != same) return fail_line("campaign expect " + want + ": id " + c.id + ", marked " + marked);
                std::cout << "  campaign expect " << want << " ok: " << c.id << std::endl;
            } else if (what == "expect-name") {
                std::string want;
                std::getline(words >> std::ws, want);
                if (c.name != want) return fail_line("campaign expect-name: \"" + c.name + "\"");
                std::cout << "  campaign expect-name ok" << std::endl;
            } else if (what == "expect-file") {  // phase 4.9: NAME same|other: the campaign of a file of the saves folder, across sessions
                std::string name, want;
                words >> name >> want;
                const sim::SaveInfo info = sim::read_save_info(saves_dir_ / name, options_.root);
                if (!info.loadable) return fail_line("campaign expect-file " + name + ": " + info.problem);
                if ((want == "same") != (info.meta.campaign.id == c.id)) return fail_line("campaign expect-file " + name + " " + want + ": file " + info.meta.campaign.id + ", now " + c.id);
                std::cout << "  campaign expect-file " << name << " " << want << " ok: " << info.meta.campaign.id << std::endl;
            } else if (what == "expect-status") {
                std::string want;
                words >> want;
                const char* ids[] = {"complete", "legacy", "damaged", "inconsistent"};
                if (want != ids[static_cast<int>(c.status)]) return fail_line("campaign expect-status " + want + ": " + ids[static_cast<int>(c.status)]);
                std::cout << "  campaign expect-status ok: " << want << std::endl;
            } else {
                return fail_line("campaign status|mark|expect same|new|expect-name TEXT|expect-status complete|legacy|damaged|inconsistent");
            }
            continue;
        }
        // Phase 4.9: the end-to-end runs. "game mark|expect same|changed": the game in progress (checksum, date, player,
        // scenario, campaign) against the mark. "file mark|expect NAME same|changed|absent": a file of the saves folder,
        // by its bytes. "write-fault disk|denied|interrupted|rename": the next write fails there (sim::save_testing).
        // "load-ui NAME": a load along the Load page's path (request_load, the other thread, finish_load, the error
        // window). "expect-error TEXT|none" and "expect-result TEXT": the error window and the Save page's outcome.
        // "touch NAME" and "wait-for NAME SECONDS": two sessions in step. "first-frame LABEL": the time of one frame.
        if (command == "game") {
            struct Mark {
                std::uint64_t checksum = 0;
                std::string date, player, scenario, campaign;
            };
            static Mark marked;
            std::string what;
            words >> what;
            if (!sim_) return fail_line("game needs a campaign");
            const Mark now{sim_->checksum(), sim::format_iso(sim_->state().date()), sim_->state().player, sim_->state().scenario, campaign_identity_.id};
            const auto text = [](const Mark& m) {
                char hex[20];
                std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(m.checksum));
                return std::string(hex) + " " + m.date + " " + m.player + " " + m.scenario + " " + m.campaign;
            };
            if (what == "mark") {
                marked = now;
                std::cout << "  game marked: " << text(now) << std::endl;
            } else if (what == "expect") {
                std::string want;
                words >> want;
                const bool same = now.checksum == marked.checksum && now.date == marked.date && now.player == marked.player && now.scenario == marked.scenario &&
                                  now.campaign == marked.campaign;
                if ((want == "same") != same) return fail_line("game expect " + want + ": marked " + text(marked) + ", now " + text(now));
                std::cout << "  game expect " << want << " ok: " << text(now) << std::endl;
            } else {
                return fail_line("game mark|expect same|changed");
            }
            continue;
        }
        if (command == "file") {
            static std::map<std::string, std::string> marked;
            std::string what, name, want;
            words >> what >> name >> want;
            const std::filesystem::path p = saves_dir_ / std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(name.data()), name.size()));
            std::string now = "absent";
            if (std::filesystem::exists(p)) {
                std::ifstream bytes(p, std::ios::binary);
                std::ostringstream b;
                b << bytes.rdbuf();
                now = provinces::sha256_hex(b.str());
            }
            if (what == "mark") {
                marked[name] = now;
                std::cout << "  file marked: " << name << " " << now.substr(0, 16) << std::endl;
            } else if (what == "expect") {
                const bool ok = want == "absent" ? now == "absent" : want == "same" ? now == marked[name] : now != marked[name] && now != "absent";
                if (!ok) return fail_line("file expect " + name + " " + want + ": marked " + marked[name].substr(0, 16) + ", now " + now.substr(0, 16));
                std::cout << "  file expect " << name << " " << want << " ok: " << now.substr(0, 16) << std::endl;
            } else {
                return fail_line("file mark NAME | file expect NAME same|changed|absent");
            }
            continue;
        }
        if (command == "write-fault") {
            std::string what;
            words >> what;
            using F = sim::save_testing::Fault;
            const F f = what == "disk" ? F::DiskFull : what == "denied" ? F::Denied : what == "interrupted" ? F::Interrupted : what == "rename" ? F::Rename : F::None;
            if (f == F::None) return fail_line("write-fault disk|denied|interrupted|rename");
            sim::save_testing::inject_write_fault(f);
            std::cout << "  write-fault: the next write fails (" << what << ")" << std::endl;
            continue;
        }
        if (command == "load-ui") {
            std::string name;
            std::getline(words >> std::ws, name);
            const std::filesystem::path p = saves_dir_ / std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(name.data()), name.size()));
            request_load(p, name);
            for (int i = 0; i < 20 && pending_.kind != PendingKind::None; ++i) frame();  // drawn, started, waited for (scripts), finished
            std::cout << "  load-ui " << name << ": " << (op_error_.empty() ? "loaded" : "refused: " + op_error_) << std::endl;
            continue;
        }
        if (command == "expect-error" || command == "expect-result") {
            std::string want;
            std::getline(words >> std::ws, want);
            const std::string& got = command == "expect-error" ? op_error_ : save_result_;
            if (want == "none" ? !got.empty() : got.find(want) == std::string::npos) return fail_line(command + " \"" + want + "\": \"" + got + "\"");
            std::cout << "  " << command << " ok: " << (got.empty() ? "none" : got) << std::endl;
            continue;
        }
        if (command == "touch" || command == "wait-for") {
            std::string name;
            int seconds = 0;
            words >> name >> seconds;
            const std::filesystem::path p = saves_dir_ / name;
            if (command == "touch") {
                std::ofstream(p, std::ios::binary) << "step\n";
                std::cout << "  touch " << name << std::endl;
                continue;
            }
            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(std::max(1, seconds));
            while (!std::filesystem::exists(p) && std::chrono::steady_clock::now() < until) SDL_Delay(100);
            if (!std::filesystem::exists(p)) return fail_line("wait-for " + name + ": not there after " + std::to_string(seconds) + " s");
            std::cout << "  wait-for " << name << " ok" << std::endl;
            continue;
        }
        if (command == "first-frame") {
            std::string label;
            words >> label;
            const auto t0 = std::chrono::steady_clock::now();
            frame();
            std::cout << "  first-frame " << label << ": " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() << " ms" << std::endl;
            continue;
        }
        if (command == "os-close") {
            // Phase 4.9B: a real close of the window, by the message Windows itself sends: "x" the system command of the
            // title bar's X (WM_SYSCOMMAND SC_CLOSE), "altf4" the Alt+F4 key as the window receives it (WM_SYSKEYDOWN F4,
            // Alt held: Windows turns it into the same close), "close" WM_CLOSE (the taskbar's "Chiudi finestra"). Then
            // the events go through handle(), as in the main loop, until SDL's quit arrives (up to 3 s).
            std::string how;
            words >> how;
#ifdef _WIN32
            HWND hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window_), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
            if (!hwnd) return fail_line("os-close: no window handle");
            const std::uint32_t before = window_close_events_;
            if (how == "x") PostMessageW(hwnd, WM_SYSCOMMAND, SC_CLOSE, 0);
            else if (how == "close") PostMessageW(hwnd, WM_CLOSE, 0, 0);
            else if (how == "altf4") {
                // The keys as Windows delivers Alt+F4 to the window: Alt down, F4 down (SDL sees Alt held and asks to close,
                // SDL_windowsevents.c), F4 up, Alt up. Posted messages, not a physical keyboard.
                const auto key = [hwnd](UINT msg, WPARAM vk, bool up) {
                    LPARAM l = 1 | (static_cast<LPARAM>(MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC)) << 16) | (LPARAM{1} << 29);
                    if (up) l |= (LPARAM{1} << 30) | (LPARAM{1} << 31);
                    PostMessageW(hwnd, msg, vk, l);
                };
                key(WM_SYSKEYDOWN, VK_MENU, false);
                key(WM_SYSKEYDOWN, VK_F4, false);
                key(WM_SYSKEYUP, VK_F4, true);
                key(WM_KEYUP, VK_MENU, true);
            } else {
                return fail_line("os-close x|altf4|close");
            }
            const Uint64 until = SDL_GetTicks() + 3000;
            while (SDL_GetTicks() < until && window_close_events_ == before) {
                for (SDL_Event e; SDL_PollEvent(&e);) handle(e);
                if (running_) frame();
                SDL_Delay(5);
            }
            if (window_close_events_ == before) return fail_line("os-close " + how + ": no quit event from SDL within 3 s");
            if (running_) frame();
            std::cout << "  os-close " << how << ": quit event received; " << (running_ ? (exit_question_ ? "the exit question is open" : "the game goes on") : "the game is closing")
                      << std::endl;
            continue;
#else
            return fail_line("os-close: Windows only");
#endif
        }
        if (command == "exit-question" || command == "quick-conflict") {  // expect open|closed (phase 4.9B)
            std::string what, want;
            words >> what >> want;
            const bool open = command == "exit-question" ? exit_question_.has_value() : quick_conflict_.has_value();
            if (what != "expect" || (want != "open" && want != "closed")) return fail_line(command + " expect open|closed");
            if (open != (want == "open")) return fail_line(command + " expect " + want + ": it is " + (open ? "open" : "closed"));
            std::cout << "  " << command << " " << want << " ok" << (exit_question_ && command == "exit-question" ? ": " + exit_question_->changes : std::string()) << std::endl;
            continue;
        }
        if (command == "unsaved") {  // expect yes|no: what an exit would ask about (phase 4.9B)
            std::string what, want;
            words >> what >> want;
            const std::string changes = unsaved_changes();
            if (what != "expect" || (want != "yes" && want != "no")) return fail_line("unsaved expect yes|no");
            if (changes.empty() == (want == "yes")) return fail_line("unsaved expect " + want + ": \"" + changes + "\"");
            std::cout << "  unsaved " << want << " ok" << (changes.empty() ? std::string() : ": " + changes) << std::endl;
            continue;
        }
        if (command == "autosave-stream") {  // expect FILE same|other: this session writes the stream of that autosave or not
            std::string what, name, want;
            words >> what >> name >> want;
            const auto n = game::parse_autosave_name(name);
            if (what != "expect" || !n || (want != "same" && want != "other")) return fail_line("autosave-stream expect AUTOSAVE-FILE same|other");
            const bool same = autosave_stream_ == n->stream;
            if (same != (want == "same")) return fail_line("autosave-stream expect " + want + ": this session writes " + (autosave_stream_.empty() ? std::string("none yet") : autosave_stream_));
            std::cout << "  autosave-stream " << want << " ok: " << (autosave_stream_.empty() ? std::string("none yet (its own at the first autosave)") : autosave_stream_) << std::endl;
            continue;
        }
        if (command == "autosave-status") {
            std::cout << "  autosave: " << autosave_status() << " | stream " << (autosave_stream_.empty() ? "-" : autosave_stream_) << ", marker "
                      << (session_.running ? "running" : "closed") << ", last " << (session_.last_autosave.empty() ? "-" : session_.last_autosave) << std::endl;
            continue;
        }
        if (command == "scene" || command == "menu" || command == "pause-menu" || command == "shell" || command == "saves" || command == "hold-load" || command == "wait-load" || command == "audio" || command == "catalog") {  // the shell (docs/main-menu.md)
            if (!run_menu_command(line, error)) return fail_line(error);
            continue;
        }
        if (command == "expect-shell") {  // TEXT: the scene and what is open, as "shell" prints it ("partita > pausa")
            std::string expected;
            std::getline(words >> std::ws, expected);
            if (shell_.describe() != expected) return fail_line("expect-shell: \"" + shell_.describe() + "\", expected \"" + expected + "\"");
            std::cout << "  expect-shell ok: " << expected << std::endl;
            continue;
        }
        if (command == "tick") {  // MS of real time through the main loop's steps: frames and the calendar (paused or not)
            int ms = 0;
            if (!(words >> ms) || ms < 0) return fail_line("tick MS");
            Uint64 last = SDL_GetTicksNS();
            const Uint64 until = last + static_cast<Uint64>(ms) * 1'000'000ull;
            while (SDL_GetTicksNS() < until) {
                frame();
                SDL_Delay(5);
                const Uint64 now = SDL_GetTicksNS();
                step_simulation(static_cast<double>(now - last) / 1e9);
                last = now;
            }
            std::cout << "  tick " << ms << " ms: " << shell_.describe() << ", date " << (sim_ ? sim::format_iso(sim_->state().date()) : std::string("-")) << std::endl;
            continue;
        }
        if (command == "mark-date" || command == "expect-date") {  // the campaign's date now; then "same" or "advanced" since the mark
            if (!sim_) return fail_line(command + " needs a campaign");
            const std::string now = sim::format_iso(sim_->state().date());
            if (command == "mark-date") {
                marked_date_ = now;
                std::cout << "  date marked: " << now << std::endl;
                continue;
            }
            std::string what;
            words >> what;
            const bool same = now == marked_date_;
            if ((what == "same") != same || (what != "same" && what != "advanced"))
                return fail_line("expect-date " + what + ": marked " + marked_date_ + ", now " + now);
            std::cout << "  expect-date " << what << " ok: marked " << marked_date_ << ", now " << now << std::endl;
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
            if (tag == "any" ? actual == "none" : actual != tag) return fail_line("expect-state " + tag + ", got " + actual);
            std::cout << "  expect-state " << tag << ": ok (" << actual << ")" << std::endl;
            continue;
        }
        if (command == "close") {
            close_state_card();
            std::string what;
            if ((words >> what) && what == "province") close_province_panel();  // ED-3.5: "close province" closes its panel too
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
            reset_card_scroll();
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

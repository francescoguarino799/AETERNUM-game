// Saves, loading and scenarios on screen (GUI phase 2.13; docs/reports/gui/PHASE_2_13_SAVE_SYSTEM.md, _LOAD_SYSTEM.md,
// _SCENARIO_SELECTION.md, _UX.md). Everything is drawn with the interface components (src/ui) in the language of the
// menu and the pause: the same column, pages, modals and tokens. The files are written and read by sim/save.cpp; what
// the lists show and the names allowed are game/save_catalog.cpp's. Nothing here deletes a file.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>

#include <SDL3/SDL.h>

#include "app/application.hpp"
#include "app/version.hpp"
#include "map/lod.hpp"
#include "render/offscreen.hpp"
#include "ui/components.hpp"
#include "ui/layout.hpp"

namespace aeternum::app {

namespace fs = std::filesystem;

namespace {

// Changes when the file is written again: its time and its size.
std::uint64_t file_stamp(const fs::path& p) {
    std::error_code ec;
    const auto time = fs::last_write_time(p, ec);
    const std::uint64_t t = ec ? 0 : static_cast<std::uint64_t>(time.time_since_epoch().count());
    const std::uint64_t size = fs::file_size(p, ec);
    return (t * 1315423911ull) ^ (ec ? 0 : size);
}

// "x.json" -> "x.preview.bmp": the picture of the map written beside a save.
fs::path preview_path(const fs::path& save) {
    fs::path p = save;
    p.replace_extension(".preview.bmp");
    return p;
}

std::string scenario_title(const std::vector<game::ScenarioInfo>& list, const std::string& id) {
    for (const game::ScenarioInfo& s : list)
        if (s.id == id) return s.name;
    return id;
}

std::string game_date_label(const std::string& iso) {
    if (const auto d = sim::parse_date(iso)) return sim::format_it(*d);
    return iso;
}

}  // namespace

// --- the list of saves ------------------------------------------------------------------------------------

void Application::refresh_saves() {
    if (scenarios_.empty()) {  // the scenarios' names, for the rows
        geo::IssueLog log;
        scenarios_ = game::list_scenarios(options_.root, log);
    }
    std::vector<sim::SaveInfo> out;
    std::map<std::string, std::pair<std::uint64_t, sim::SaveInfo>> next;
    std::error_code ec;
    for (fs::directory_iterator it(saves_dir_, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path p = it->path();
        std::error_code fe;
        if (p.extension() != ".json" || !it->is_regular_file(fe)) continue;
        const std::string key = game::utf8_path(p);
        const std::uint64_t stamp = file_stamp(p);
        const auto found = save_scan_.find(key);
        // A file read before and not written since is not read again (the integrity check reads all of it).
        sim::SaveInfo info = found != save_scan_.end() && found->second.first == stamp ? found->second.second : sim::read_save_info(p, options_.root);
        next[key] = {stamp, info};
        out.push_back(std::move(info));
    }
    std::sort(out.begin(), out.end(), [](const sim::SaveInfo& a, const sim::SaveInfo& b) {
        return a.meta.saved_at != b.meta.saved_at ? a.meta.saved_at > b.meta.saved_at : a.path < b.path;
    });
    save_scan_ = std::move(next);
    saves_ = std::move(out);
    load_rows_ = game::arrange_saves(saves_, load_query_);
}

// --- operations that take time ------------------------------------------------------------------------------

void Application::request_load(fs::path file, std::string title) {
    if (pending_.kind != PendingKind::None) return;  // one at a time: a second click waits for nothing
    poll_write_job(true);  // a save being written ends before another game replaces this one
    pending_ = Pending{PendingKind::Load, file, std::move(title), false, false};
    load_confirm_.clear();
    std::cout << "load requested: " << game::utf8_path(file.filename()) << std::endl;
}

void Application::request_save(const std::string& name, bool replace) {
    if (pending_.kind != PendingKind::None) return;
    pending_ = Pending{PendingKind::Save, {}, name, replace, false};
    save_result_.clear();
}

void Application::perform_pending() {
    if (pending_.kind == PendingKind::None || !pending_.shown || pending_.writing) return;
    const Pending p = pending_;
    pending_ = Pending{};
    std::string error;
    if (p.kind == PendingKind::Load) {
        // Phase 2.14: step 1 on another thread; "in corso" stays, with its phase and a way out.
        LoadJob job;
        job.file = p.file;
        job.title = p.name;
        job.started = std::chrono::steady_clock::now();
        job.result = std::async(std::launch::async, [file = p.file, root = options_.root]() {
            std::string e;
            std::vector<std::string> warnings;
            sim::SaveMeta meta;
            auto sim = sim::load_save(file, root, e, warnings, &meta);
            return std::make_tuple(std::move(sim), meta, std::move(warnings), e);
        });
        load_job_ = std::move(job);
        pending_ = p;
        pending_.writing = true;  // the overlay stays until poll_load_job ends it
        if (!options_.editor_script.empty() && !hold_load_) poll_load_job();  // scripts: done in this frame, as before 2.14
        return;
    }
    // Save: the name was checked when it was asked for; checked again, the folder may have changed since.
    const game::NameCheck check = game::check_save_name(p.name);
    if (!check.ok) {
        save_result_ok_ = false;
        save_result_ = check.reason;
        return;
    }
    // A file of the same name is replaced only after the question was answered yes (it may have appeared since).
    std::error_code ec;
    if (!p.replace && fs::exists(game::save_path(saves_dir_, check.name), ec)) {
        save_result_ok_ = false;
        save_result_ = "Esiste già «" + check.name + "»: niente è stato sovrascritto. Salva di nuovo per decidere se sostituirlo.";
        refresh_saves();
        return;
    }
    if (start_save_job(check.name + ".json", game::SaveKind::Manual, check.name, error)) {
        pending_ = p;  // "in corso" stays until the file is written and verified (poll_write_job)
        pending_.writing = true;
        return;
    }
    save_result_ok_ = false;
    save_result_ = "Salvataggio non riuscito: " + error + ".";
    op_error_title_ = "Salvataggio non riuscito";
    op_error_ = error + ". Il salvataggio precedente con lo stesso nome, se c'era, è intatto.";
    std::cout << "save failed: " << error << std::endl;
    refresh_saves();
}

bool Application::start_save_job(const std::string& file_name, game::SaveKind kind, const std::string& name, std::string& error) {
    if (!sim_) {
        error = "nessuna partita in corso";
        return false;
    }
    if (write_job_) {
        error = "un altro salvataggio è in corso";
        return false;
    }
    const auto t0 = std::chrono::steady_clock::now();
    // The snapshot: a copy of the simulation, taken now and never changed. The other thread builds the text from it and
    // writes it; it reads nothing of the game that goes on (the save reads only the state's own values, none of the
    // shared statistics the copy points to).
    auto snapshot = std::make_shared<const sim::Simulation>(*sim_);
    const sim::SaveMeta meta = save_meta(kind, name);
    WriteJob job;
    job.snapshot_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    job.file = saves_dir_ / fs::path(std::u8string(reinterpret_cast<const char8_t*>(file_name.data()), file_name.size()));
    job.kind = kind;
    job.name = name;
    job.date = sim::format_it(sim_->state().date());
    if (!render_save_preview(job.preview, job.preview_w, job.preview_h)) job.preview.clear();
    job.started = std::chrono::steady_clock::now();
    job.result = std::async(std::launch::async, [snapshot = std::move(snapshot), meta, file = job.file]() {
        std::string e;
        const auto text = sim::save_text(*snapshot, meta, e);
        const bool ok = text && sim::write_save_text(*text, file, e);
        return std::pair<bool, std::string>{ok, e};
    });
    write_job_ = std::move(job);
    return true;
}

void Application::poll_write_job(bool wait) {
    if (!write_job_) return;
    if (!wait && write_job_->result.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    WriteJob job = std::move(*write_job_);
    write_job_.reset();
    const auto [ok, error] = job.result.get();
    const double write_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - job.started).count();
    const bool picture = ok && !job.preview.empty() && write_preview_file(job.file, std::move(job.preview), job.preview_w, job.preview_h);
    if (ok)
        std::cout << "saved " << game::utf8_path(job.file) << " (" << game::save_kind_label(job.kind) << ", snapshot " << static_cast<int>(job.snapshot_ms)
                  << " ms on the game's thread, built, written and verified in " << static_cast<int>(write_ms) << " ms on another" << (picture ? ", preview" : ", no preview")
                  << ")" << std::endl;
    else
        std::cout << "save failed: " << game::utf8_path(job.file.filename()) << ": " << error << std::endl;
    const bool manual = pending_.kind == PendingKind::Save && pending_.writing;
    switch (job.kind) {
        case game::SaveKind::Auto: notify(ok ? "Salvataggio automatico: " + job.date : "Salvataggio automatico non riuscito: " + error); break;
        case game::SaveKind::Quick: notify(ok ? std::string("Partita salvata: salvataggio rapido (F9 per riprenderlo)") : "Salvataggio rapido non riuscito: " + error); break;
        default:
            if (ok) notify("Partita salvata: «" + job.name + "»");
            break;
    }
    if (manual) {
        pending_ = Pending{};
        save_result_ok_ = ok;
        save_result_ = ok ? "Salvataggio completato: «" + job.name + "»." : "Salvataggio non riuscito: " + error + ".";
        if (!ok) {
            op_error_title_ = "Salvataggio non riuscito";
            op_error_ = error + ". Il salvataggio precedente con lo stesso nome, se c'era, è intatto.";
        }
    }
    refresh_saves();
}

void Application::poll_load_job() {
    for (auto it = cancelled_loads_.begin(); it != cancelled_loads_.end();) {  // cancelled: their results are thrown away
        if (it->result.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            (void)it->result.get();
            std::cout << "load cancelled: " << game::utf8_path(it->file.filename()) << " read and thrown away, nothing changed" << std::endl;
            it = cancelled_loads_.erase(it);
        } else {
            ++it;
        }
    }
    if (!load_job_) return;
    // Editor scripts wait for the load (the same result in the same frame as before 2.14), unless "hold-load on" lets them
    // see it in progress.
    if (!options_.editor_script.empty() && !hold_load_) load_job_->result.wait();
    if (load_job_->result.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    LoadJob job = std::move(*load_job_);
    load_job_.reset();
    auto [loaded, meta, warnings, error] = job.result.get();
    const double read_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - job.started).count();
    pending_ = Pending{};
    if (!loaded) {
        op_error_title_ = "Impossibile caricare la partita";
        op_error_ = error + ".";
        if (shell_.game_in_progress()) op_error_ += " La partita in corso non è stata toccata.";
        if (shell_.scene() == Scene::Map) clock_.set_paused(true);
        play_cue("ui.error");
        std::cout << "load failed: " << error << " (the current session is unchanged)" << std::endl;
        refresh_saves();
        return;
    }
    const bool from_start = shell_.scene() == Scene::Start;
    const auto t1 = std::chrono::steady_clock::now();
    finish_load(std::move(*loaded), meta, std::move(warnings), job.file);
    const double install_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
    std::cout << "load timing: read, checked and rebuilt in " << static_cast<int>(read_ms) << " ms on another thread, installed in " << static_cast<int>(install_ms)
              << " ms on the game's" << std::endl;
    if (from_start) {
        SDL_StopTextInput(window_);
        start_preview_.reset();
        label_blockers_.clear();
    }
}

void Application::draw_pending(ui::Context& c) {
    if (pending_.kind == PendingKind::None) return;
    const ui::Theme& t = ui_theme_;
    const ui::Rect vp = c.viewport();
    const float w = std::min(520.0f, vp.w - 32.0f), h = pending_.kind == PendingKind::Load && load_job_ ? 196.0f : 132.0f;
    const ui::Rect box{(vp.w - w) * 0.5f, (vp.h - h) * 0.5f, w, h};
    c.begin_modal("pending", box, "");
    const ui::Rect inner = ui::inset(box, ui::Insets::all(t.size("space.6")));
    const bool load = pending_.kind == PendingKind::Load;
    ui::label(c, ui::Rect{inner.x, inner.y, inner.w, c.line_height(ui::Face::Historic, t.size("font.xl"), "title")},
              load ? "Caricamento in corso…" : "Salvataggio in corso…", ui::TextStyle{ui::Face::Historic, t.size("font.xl"), t.color("text.gold"), ui::Align::Start, false},
              "pending.title");
    std::string body = (load ? "«" : "Si scrive e si verifica «") + pending_.name + "»";
    if (load && load_job_) {
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - load_job_->started).count();
        char secs[32];
        std::snprintf(secs, sizeof secs, "%.1f s", s);
        body += ": fase 1 di 2, lettura del file, verifica dell'integrità e ricostruzione del mondo (" + std::string(secs) +
                "). La partita in corso non è ancora toccata: si può annullare.";
    } else if (load) {
        body += ": fase 2 di 2, la partita prende il posto di quella in corso.";
    } else {
        body += ". Nient'altro si può fare finché non è finito.";
    }
    const ui::Rect text_box{inner.x, inner.y + 44.0f, inner.w, inner.h - 44.0f};
    (void)ui::paragraph(c, text_box, body, ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary"));
    if (load && load_job_) {  // the way out of step 1: the result, when it comes, is thrown away
        const float bw = c.text_width(ui::Face::UiBold, t.size("font.md"), "Annulla") + t.size("space.4") * 2 + 8.0f;
        ui::ButtonOptions o = ui::ButtonOptions::of(ui::ButtonStyle::Secondary);
        o.description = "Il file letto viene scartato: nulla cambia.";
        if (ui::button(c, "pending.cancel", "Annulla", ui::Rect{box.x + box.w - bw - t.size("space.6"), box.y + box.h - t.size("control.standard") - t.size("space.4"), bw,
                                                                t.size("control.standard")}, o) ||
            c.escape_for("pending")) {
            cancelled_loads_.push_back(std::move(*load_job_));
            load_job_.reset();
            pending_ = Pending{};
            std::cout << "load cancelled by the player: the game in progress stays" << std::endl;
            c.end_modal();
            return;
        }
    }
    c.end_modal();
    pending_.shown = true;
}

void Application::draw_op_error(ui::Context& c) {
    if (op_error_.empty()) return;
    // The cause, and one way out: there is nothing to choose (the game in progress, if any, is as it was).
    const ui::Theme& t = ui_theme_;
    const ui::Rect vp = c.viewport();
    const float pad = t.size("space.6"), gap = t.size("space.4"), ch = t.size("control.standard");
    const float w = std::min(560.0f, vp.w - t.size("space.8") * 2);
    const ui::TextStyle body = ui::text_style(c, ui::Face::Ui, "font.md", "text.primary");
    const float title_h = c.line_height(ui::Face::Historic, t.size("font.xl"), "title") + t.size("space.1");
    const float body_h = ui::paragraph_height(c, w - pad * 2, op_error_, body);
    const float h = std::min(vp.h - 32.0f, pad + title_h + gap + body_h + gap + ch + pad);
    const ui::Rect box{(vp.w - w) * 0.5f, (vp.h - h) * 0.5f, w, h};
    c.begin_modal("op.error", box, "op.error.close");
    ui::Rect inner = ui::inset(box, ui::Insets::all(pad));
    ui::label(c, ui::take_top(inner, title_h, gap), op_error_title_, ui::TextStyle{ui::Face::Historic, t.size("font.xl"), t.color("text.gold"), ui::Align::Start, false});
    const ui::Rect actions = ui::take_bottom(inner, ch, gap);
    (void)ui::paragraph(c, inner, op_error_, body);
    const float bw = c.text_width(ui::Face::UiBold, t.size("font.md"), "Chiudi") + t.size("space.4") * 2 + 8.0f;
    const bool close = ui::button(c, "op.error.close", "Chiudi", ui::Rect{actions.x + actions.w - bw, actions.y, bw, ch}, ui::ButtonOptions::of(ui::ButtonStyle::Primary));
    if (close || c.escape_for("op.error")) {
        op_error_.clear();
        op_error_title_.clear();
    }
    c.end_modal();
}

void Application::draw_load_confirm(ui::Context& c) {
    if (load_confirm_.empty() || pending_.kind != PendingKind::None) return;
    const ui::ConfirmResult r = ui::confirm(c, "load.confirm", "Caricare «" + load_confirm_title_ + "»?",
                                            "La partita in corso viene sostituita da quella salvata. I progressi non salvati andranno persi.", "Carica", "Annulla");
    if (r == ui::ConfirmResult::Confirm) request_load(load_confirm_, load_confirm_title_);
    else if (r == ui::ConfirmResult::Cancel) load_confirm_.clear();
}

bool Application::continue_game() {
    refresh_saves();
    const auto i = game::continue_save(saves_);
    if (!i) {
        menu_notice_ = "Nessun salvataggio valido da riprendere.";
        return false;
    }
    request_load(saves_[*i].path, game::save_title(saves_[*i]));
    return true;
}

bool Application::quick_load() {
    poll_write_job(true);  // a quick save being written is the one to load
    refresh_saves();
    const auto it = std::find_if(saves_.begin(), saves_.end(), [](const sim::SaveInfo& s) { return game::utf8_path(s.path.filename()) == game::kQuickSaveFile; });
    if (it == saves_.end()) {
        notify("Caricamento rapido non disponibile: nessun salvataggio rapido (F5)");
        return false;
    }
    // A damaged quick save is not hidden: the load is tried and its cause said, the game left as it is.
    request_load(it->path, "Salvataggio rapido");
    return true;
}

void Application::sync_text_input() {
    if (!ui_ || window_ == nullptr) return;
    const bool want = ui_->text_input_active();
    if (want == text_input_on_) return;
    text_input_on_ = want;
    if (want) SDL_StartTextInput(window_);
    else SDL_StopTextInput(window_);
}

// --- pictures --------------------------------------------------------------------------------------------------

bool Application::write_save_preview(const fs::path& save_file) {
    std::vector<std::uint8_t> pixels;
    int w = 0, h = 0;
    return render_save_preview(pixels, w, h) && write_preview_file(save_file, std::move(pixels), w, h);
}

bool Application::render_save_preview(std::vector<std::uint8_t>& pixels, int& width, int& height) {
    if (!renderer_ || !projection_ || !world_ || !sim_) return false;
    // The player's territory as the map shows it now, otherwise the world: a picture of this game, nothing else.
    constexpr int kW = 320, kH = 180;
    map::Camera cam(projection_->world_width(), projection_->min_y(), projection_->max_y());
    cam.set_viewport(kW, kH);
    cam.fit_world();
    const std::string& player = sim_->state().player;
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    if (!player.empty() && campaign_)
        for (const auto& [id, st] : campaign_->provinces) {
            if (st.owner != player) continue;
            if (const world::ProvinceRecord* p = world_->province(id)) {
                const geo::Vec2 q = projection_->forward(p->label_point);
                x0 = std::min(x0, q.x), x1 = std::max(x1, q.x), y0 = std::min(y0, q.y), y1 = std::max(y1, q.y);
            }
        }
    if (x0 <= x1) {
        const double span_x = std::max(x1 - x0, 1.0) * 1.6 + 6.0, span_y = std::max(y1 - y0, 1.0) * 1.6 + 4.0;
        cam.set_pixels_per_unit(std::min(kW / span_x, kH / span_y));
        cam.set_center({(x0 + x1) * 0.5, (y0 + y1) * 0.5});
    }
    render::OffscreenTarget target;
    if (!target.create(kW, kH, 4).empty()) return false;
    target.bind();
    render::FrameOptions o;
    o.mode = mode_;
    o.detail = map::choose_detail(cam.pixels_per_unit());
    o.show_rivers = show_rivers_;
    o.show_occupation = show_occupation_;
    renderer_->render(cam, o);
    pixels = target.read_rgba();
    render::OffscreenTarget::unbind();
    gl::Viewport(0, 0, camera_->viewport_width(), camera_->viewport_height());
    for (std::size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
    width = kW, height = kH;
    return true;
}

bool Application::write_preview_file(const fs::path& save_file, std::vector<std::uint8_t> pixels, int width, int height) {
    if (pixels.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4) return false;
    SDL_Surface* surface = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_ABGR8888, pixels.data(), width * 4);
    if (surface == nullptr) return false;
    const fs::path out = preview_path(save_file);
    fs::path tmp = out;
    tmp += ".tmp";
    const bool ok = SDL_SaveBMP(surface, game::utf8_path(tmp).c_str());
    SDL_DestroySurface(surface);
    std::error_code ec;
    if (ok) fs::rename(tmp, out, ec);
    if (!ok || ec) {
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

gl::GLuint Application::save_preview(const fs::path& save_file) {
    const fs::path p = preview_path(save_file);
    const std::string key = game::utf8_path(p);
    std::error_code ec;
    if (!fs::exists(p, ec)) return 0;
    const std::uint64_t stamp = file_stamp(p);
    if (const auto it = save_previews_.find(key); it != save_previews_.end()) {
        if (it->second.first == stamp) return it->second.second;
        if (it->second.second != 0) render::MapRenderer::destroy_texture(it->second.second);
        save_previews_.erase(it);
    }
    gl::GLuint texture = 0;
    if (SDL_Surface* loaded = SDL_LoadBMP(key.c_str())) {
        if (SDL_Surface* rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_ABGR8888)) {
            std::vector<std::uint8_t> pixels(static_cast<std::size_t>(rgba->w) * static_cast<std::size_t>(rgba->h) * 4);
            for (int y = 0; y < rgba->h; ++y)
                std::copy_n(static_cast<const std::uint8_t*>(rgba->pixels) + static_cast<std::ptrdiff_t>(y) * rgba->pitch, static_cast<std::size_t>(rgba->w) * 4,
                            pixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(rgba->w) * 4);
            texture = render::MapRenderer::create_image_texture(rgba->w, rgba->h, pixels.data());
            SDL_DestroySurface(rgba);
        }
        SDL_DestroySurface(loaded);
    }
    save_previews_[key] = {stamp, texture};
    return texture;
}

void Application::prepare_scenario_preview() {
    if (shell_.top() != Page::Scenarios || scenarios_.empty() || !renderer_ || !world_ || !projection_) return;
    const game::ScenarioInfo& s = scenarios_[static_cast<std::size_t>(std::clamp(scenario_index_, 0, static_cast<int>(scenarios_.size()) - 1))];
    if (!s.available || scenario_previews_.contains(s.id)) return;
    geo::IssueLog log;
    auto campaign = world::load_campaign(options_.root / "data/campaigns" / s.id / "campaign.json", log);
    if (!campaign) {
        scenario_previews_[s.id] = 0;
        return;
    }
    // The political map of the scenario's own file, framed on the provinces it gives a holder: the real data, drawn by
    // the map's renderer. The colours of the map in use are put back right after.
    world::Campaign* before = campaign_;
    const render::MapMode mode_before = mode_;
    campaign_ = &*campaign;
    apply_mode(render::MapMode::Political);
    constexpr int kW = 640, kH = 360;
    map::Camera cam(projection_->world_width(), projection_->min_y(), projection_->max_y());
    cam.set_viewport(kW, kH);
    cam.fit_world();
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (const auto& [id, st] : campaign->provinces) {
        if (st.owner.empty()) continue;
        if (const world::ProvinceRecord* p = world_->province(id)) {
            const geo::Vec2 q = projection_->forward(p->label_point);
            x0 = std::min(x0, q.x), x1 = std::max(x1, q.x), y0 = std::min(y0, q.y), y1 = std::max(y1, q.y);
        }
    }
    if (x0 <= x1) {
        const double span_x = std::max(x1 - x0, 1.0) * 1.15 + 4.0, span_y = std::max(y1 - y0, 1.0) * 1.15 + 3.0;
        cam.set_pixels_per_unit(std::min(kW / span_x, kH / span_y));
        cam.set_center({(x0 + x1) * 0.5, (y0 + y1) * 0.5});
    }
    gl::GLuint texture = 0;
    render::OffscreenTarget target;
    if (target.create(kW, kH, 4).empty()) {
        target.bind();
        render::FrameOptions o;
        o.mode = render::MapMode::Political;
        o.detail = map::choose_detail(cam.pixels_per_unit());
        o.show_rivers = true;
        renderer_->render(cam, o);
        std::vector<std::uint8_t> pixels = target.read_rgba();
        render::OffscreenTarget::unbind();
        for (std::size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
        texture = render::MapRenderer::create_image_texture(kW, kH, pixels.data());
    }
    gl::Viewport(0, 0, camera_->viewport_width(), camera_->viewport_height());
    campaign_ = before;
    apply_mode(mode_before);
    scenario_previews_[s.id] = texture;
    std::cout << "scenario preview: " << s.id << (texture ? " rendered" : " not rendered") << std::endl;
}

// --- the Scenarios page ------------------------------------------------------------------------------------

void Application::open_scenarios(bool new_game) {
    geo::IssueLog log;
    scenarios_ = game::list_scenarios(options_.root, log);
    scenarios_for_new_game_ = new_game;
    int index = 0;  // the scenario of the last game, otherwise the first (the whole world)
    for (std::size_t i = 0; i < scenarios_.size(); ++i)
        if (scenarios_[i].id == options_.campaign && scenarios_[i].available) index = static_cast<int>(i);
    scenario_index_ = index;
    open_menu_page(Page::Scenarios);
    if (ui_ && !scenarios_.empty()) ui_->focus().set("scenario.row." + std::to_string(scenario_index_), false);
}

void Application::draw_scenarios_page(const ui::Rect& area) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    ui::Rect body = area;
    const ui::TextStyle secondary = ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary");
    const std::string intro = scenarios_for_new_game_ ? "Nuova partita · passo 1 di 2: lo scenario. Poi la nazione, sulla mappa dello scenario."
                                                      : "Gli scenari presenti nei dati del gioco, con quello che i loro file dicono.";
    const ui::Rect intro_box = ui::take_top(body, ui::paragraph_height(c, body.w, intro, secondary), t.size("space.3"));
    (void)ui::paragraph(c, intro_box, intro, secondary);
    if (scenarios_.empty()) {
        (void)ui::paragraph(c, body, "Nessuno scenario in data/campaigns.", ui::text_style(c, ui::Face::UiBold, "font.lg", "status.warning"));
        return;
    }
    scenario_index_ = std::clamp(scenario_index_, 0, static_cast<int>(scenarios_.size()) - 1);
    // The action of the page, bottom right, on the row of "Indietro" (drawn by the page under this area).
    const ui::Rect actions{area.x, area.y + area.h + t.size("space.3"), area.w, t.size("control.standard")};
    const game::ScenarioInfo& sel = scenarios_[static_cast<std::size_t>(scenario_index_)];
    {
        ui::ButtonOptions go = ui::ButtonOptions::of(ui::ButtonStyle::Primary);
        go.enabled = sel.available && sel.playable > 0;
        go.reason = !sel.available ? "Scenario non disponibile: " + sel.unavailable_reason : "Nessuna nazione dello scenario può iniziare una partita.";
        go.description = "Apre la mappa di «" + sel.name + "» per scegliere la nazione da giocare.";
        const std::string label = "Scegli la nazione";
        const float bw = c.text_width(ui::Face::UiBold, t.size("font.md"), label) + t.size("space.4") * 2 + 8.0f;
        if (ui::button(c, "scenario.next", label, ui::Rect{actions.x + actions.w - bw, actions.y, bw, actions.h}, go)) {
            start_from_scenarios_ = true;
            open_start_screen(scenario_index_);
            return;
        }
    }
    // The list: one row per scenario; Up and Down move the choice when a row has the focus.
    const float row_h = 58.0f;
    const ui::Rect list = ui::take_top(body, std::min(row_h * static_cast<float>(scenarios_.size()), row_h * 3.0f), t.size("space.4"));
    c.fill(list, t.color("surface.sunken"), t.size("radius.control"));
    ui::list(c, "page.scenarios.list", list, static_cast<int>(scenarios_.size()), row_h, [&](int i, const ui::Rect& row) {
        const game::ScenarioInfo& s = scenarios_[static_cast<std::size_t>(i)];
        const std::string id = "scenario.row." + std::to_string(i);
        const ui::Rect box{row.x, row.y + 1.0f, row.w, row.h - 2.0f};
        const ui::Interaction in = c.interact(id, box);
        const bool on = i == scenario_index_;
        if (on || in.hovered) c.fill(box, t.color(on ? "surface.secondary" : "button.secondary.hover"), t.size("radius.control"));
        if (on) c.fill(ui::Rect{box.x, box.y + 6.0f, 3.0f, box.h - 12.0f}, t.color("accent.gold"));
        const ui::Rect inner = ui::inset(box, ui::Insets{t.size("space.4"), t.size("space.2"), t.size("space.4"), t.size("space.2")});
        const float lh = c.line_height(ui::Face::Historic, t.size("font.lg"), "title");
        ui::label(c, ui::Rect{inner.x, inner.y, inner.w, lh}, s.name,
                  ui::TextStyle{ui::Face::Historic, t.size("font.lg"), t.color(s.available ? (on ? "text.gold" : "text.primary") : "text.disabled"), ui::Align::Start, true});
        const std::string detail = s.available ? game_date_label(s.start_date) + " · " + std::to_string(s.nations) + " nazioni · " + game::scenario_status_label(s.status)
                                               : "non disponibile: " + s.unavailable_reason;
        ui::label(c, ui::Rect{inner.x, inner.y + lh, inner.w, inner.h - lh}, detail,
                  ui::text_style(c, ui::Face::Ui, "font.sm", s.available ? "text.secondary" : "status.danger", ui::Align::Start, true));
        ui::focus_ring(c, id, box);
        if (in.triggered() || (in.focused && c.focus().visible() && i != scenario_index_)) scenario_index_ = i;
        if (in.focused && c.focus().visible()) {
            const int n = static_cast<int>(scenarios_.size());
            const int to = c.key(ui::Key::Down) ? std::min(i + 1, n - 1) : c.key(ui::Key::Up) ? std::max(i - 1, 0) : i;
            if (to != i) c.focus().set("scenario.row." + std::to_string(to), true);
        }
    });

    // The card of the scenario chosen: its map, its data, its description. It scrolls when the window is short.
    const ui::TextStyle key_style = ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary");
    const ui::TextStyle value_style = ui::text_style(c, ui::Face::Ui, "font.md", "text.primary");
    std::vector<std::pair<std::string, std::string>> rows = {
        {"Identificativo", sel.id},
        {"Periodo", sel.start_date.substr(0, 4) + (sel.end_date.empty() ? "" : "–" + sel.end_date.substr(0, 4))},
        {"Data iniziale", game_date_label(sel.start_date)},
        {"Data finale", sel.end_date.empty() ? "non indicata nei dati" : game_date_label(sel.end_date) + " (regola del calendario, uguale per ogni scenario)"},
        {"Regione", game::scenario_region_label(sel)},
        {"Nazioni", std::to_string(sel.nations) + ", di cui " + std::to_string(sel.playable) + " avviabili (con almeno una provincia)"},
        {"Province", std::to_string(sel.provinces) + " con un titolare nel file dello scenario"},
        {"Stato dei dati", game::scenario_status_label(sel.status) + (sel.status == "draft" ? ": attribuzioni da verificare" : sel.status == "demo" ? ": non storico, per le prove" : "")},
        {"Versione dei dati", "campaign.json " + sel.data_version + (sel.source_dataset.empty() ? std::string(" (scritto a mano)") : ", generato da " + sel.source_dataset)},
        {"Disponibilità", sel.available ? "disponibile" : "non disponibile: " + sel.unavailable_reason},
    };
    const bool wide = body.w >= 720.0f;
    const float view_w = ui::scroll_view_width(body.w);
    const float preview_w = wide ? std::floor(view_w * 0.46f) : view_w;
    const float preview_h = std::floor(preview_w * 9.0f / 16.0f);
    const float table_w = wide ? view_w - preview_w - t.size("space.6") : view_w;
    const float key_w = std::min(150.0f, table_w * 0.36f), val_w = table_w - key_w - t.size("space.3");
    float table_h = 0;
    for (const auto& [k, v] : rows) table_h += std::max(ui::paragraph_height(c, val_w, v, value_style), c.line_height(ui::Face::Ui, t.size("font.md"))) + t.size("space.2");
    const std::string description = sel.description.empty() ? "Il file dello scenario non contiene una descrizione." : sel.description;
    const float desc_h = c.line_height(ui::Face::UiBold, t.size("font.md")) + t.size("space.2") + ui::paragraph_height(c, view_w, description, value_style);
    const float card_h = (wide ? std::max(preview_h + 22.0f, table_h) : preview_h + 22.0f + t.size("space.4") + table_h) + t.size("space.5") + desc_h;
    const ui::Scroll scroll = ui::begin_scroll(c, "page.scenarios.card", body, card_h);
    const ui::Rect view = scroll.view;
    float y = view.y - scroll.offset;
    const ui::Rect pic{view.x, y, preview_w, preview_h};
    const auto tex = scenario_previews_.find(sel.id);
    if (tex != scenario_previews_.end() && tex->second != 0) {
        c.image(tex->second, pic);
        c.frame(pic, t.size("border.hairline"), t.color("line.subtle"));
    } else {
        c.fill(pic, t.color("surface.sunken"));
        ui::label(c, pic, sel.available ? "Mappa in preparazione…" : "Nessuna mappa: lo scenario non si carica",
                  ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary", ui::Align::Center));
    }
    ui::label(c, ui::Rect{pic.x, pic.y + pic.h + 4.0f, pic.w, 18.0f}, "La mappa politica del file dello scenario, alla data iniziale.", key_style);
    float ty = wide ? y : y + preview_h + 22.0f + t.size("space.4");
    const float tx = wide ? view.x + preview_w + t.size("space.6") : view.x;
    for (const auto& [k, v] : rows) {
        const float h = std::max(ui::paragraph_height(c, val_w, v, value_style), c.line_height(ui::Face::Ui, t.size("font.md")));
        ui::label(c, ui::Rect{tx, ty, key_w, c.line_height(ui::Face::Ui, t.size("font.md"))}, k, key_style);
        (void)ui::paragraph(c, ui::Rect{tx + key_w + t.size("space.3"), ty, val_w, h}, v, value_style);
        ty += h + t.size("space.2");
    }
    y = (wide ? std::max(y + preview_h + 22.0f, ty) : ty) + t.size("space.5");
    ui::label(c, ui::Rect{view.x, y, view.w, c.line_height(ui::Face::UiBold, t.size("font.md"))}, "Descrizione nel file dello scenario",
              ui::text_style(c, ui::Face::UiBold, "font.md", "text.gold"));
    y += c.line_height(ui::Face::UiBold, t.size("font.md")) + t.size("space.2");
    (void)ui::paragraph(c, ui::Rect{view.x, y, view.w, view.h}, description, value_style);
    ui::end_scroll(c, scroll);
}

// --- the Load page -------------------------------------------------------------------------------------------

void Application::draw_load_page(const ui::Rect& area) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    ui::Rect body = area;
    // Search, order and kind: on one line when there is room.
    const float ch = t.size("control.standard");
    {
        ui::Rect bar = ui::take_top(body, ch, t.size("space.3"));
        const bool one_line = bar.w >= 640.0f;
        const float choice_w = one_line ? std::min(200.0f, bar.w * 0.25f) : (bar.w - t.size("space.3")) * 0.5f;
        ui::Rect search = bar;
        if (one_line) {
            const ui::Rect kind = ui::take_right(search, choice_w, t.size("space.3"));
            const ui::Rect order = ui::take_right(search, choice_w, t.size("space.3"));
            int filter = static_cast<int>(load_query_.filter), sort = static_cast<int>(load_query_.sort);
            if (ui::choice(c, "load.sort", order, {"Più recenti", "Per scenario", "Per nazione"}, sort)) load_query_.sort = static_cast<game::SaveSort>(sort);
            if (ui::choice(c, "load.filter", kind, {"Tutti", "Manuali", "Automatici"}, filter)) load_query_.filter = static_cast<game::SaveFilter>(filter);
        } else {
            ui::Rect second = ui::take_top(body, ch, t.size("space.3"));
            int filter = static_cast<int>(load_query_.filter), sort = static_cast<int>(load_query_.sort);
            if (ui::choice(c, "load.sort", ui::take_left(second, choice_w, t.size("space.3")), {"Più recenti", "Per scenario", "Per nazione"}, sort))
                load_query_.sort = static_cast<game::SaveSort>(sort);
            if (ui::choice(c, "load.filter", second, {"Tutti", "Manuali", "Automatici"}, filter)) load_query_.filter = static_cast<game::SaveFilter>(filter);
        }
        ui::TextFieldOptions so;
        so.placeholder = "Cerca per nome, Stato, scenario o file";
        so.max_chars = 60;
        (void)ui::text_field(c, "load.search", search, load_query_.text, so);
    }
    load_rows_ = game::arrange_saves(saves_, load_query_);
    std::size_t broken = 0;
    for (const sim::SaveInfo& s : saves_) broken += s.loadable ? 0 : 1;
    {
        std::string count = std::to_string(saves_.size()) + (saves_.size() == 1 ? " salvataggio" : " salvataggi");
        if (broken > 0) count += ", " + std::to_string(broken) + " non caricabil" + (broken == 1 ? "e" : "i") + " (mostrat" + (broken == 1 ? "o" : "i") + " in fondo, mai cancellat" + (broken == 1 ? "o" : "i") + ")";
        if (load_rows_.size() != saves_.size()) count += " · " + std::to_string(load_rows_.size()) + " mostrati";
        // Phase 2.14: one line; the folder, often long, is cut with «…» and given whole in the tooltip.
        const ui::Rect line = ui::take_top(body, c.line_height(ui::Face::Ui, t.size("font.sm")), t.size("space.2"));
        ui::label(c, line, count + " · cartella " + game::utf8_path(saves_dir_), ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary", ui::Align::Start, true), "load.count");
        ui::TooltipContent folder;
        folder.title = "Cartella dei salvataggi";
        folder.text = game::utf8_path(saves_dir_);
        c.tooltip("load.count", std::move(folder));
    }
    if (saves_.empty() || load_rows_.empty()) {
        float y = body.y + t.size("space.2");
        y += ui::paragraph(c, ui::Rect{body.x, y, std::min(body.w, 640.0f), body.h}, saves_.empty() ? "Nessun salvataggio." : "Nessun salvataggio corrisponde alla ricerca.",
                           ui::text_style(c, ui::Face::UiBold, "font.lg", "text.primary"));
        if (saves_.empty())
            (void)ui::paragraph(c, ui::Rect{body.x, y + t.size("space.2"), std::min(body.w, 640.0f), body.h},
                                "Durante una partita: «Salva» nel menu di pausa (con un nome), F5 per il salvataggio rapido, oppure il salvataggio automatico nelle Opzioni.",
                                ui::text_style(c, ui::Face::Ui, "font.md", "text.secondary"));
        return;
    }
    const float row_h = 96.0f;
    const bool busy = pending_.kind != PendingKind::None;
    ui::list(c, "page.load.list", body, static_cast<int>(load_rows_.size()), row_h, [&](int i, const ui::Rect& row) {
        const std::size_t index = load_rows_[static_cast<std::size_t>(i)];
        const sim::SaveInfo& info = saves_[index];
        const std::string id = "load.save." + std::to_string(i);
        const ui::Rect box{row.x, row.y + 2.0f, row.w, row.h - 4.0f};
        const ui::Interaction in = c.interact(id, box, info.loadable && !busy);
        if (in.hovered && info.loadable) c.fill(box, t.color("surface.raised"), t.size("radius.control"));
        c.fill(ui::Rect{box.x, box.y + box.h - 1.0f, box.w, 1.0f}, t.color("line.subtle", 0.6f));
        const sim::SaveMeta& m = info.meta;
        // The picture of the map at the moment of the save, when one was written; otherwise the state's symbol.
        const float pic_h = box.h - t.size("space.2") * 2, pic_w = std::floor(pic_h * 16.0f / 9.0f);
        const ui::Rect pic{box.x + t.size("space.3"), box.y + t.size("space.2"), pic_w, pic_h};
        if (const gl::GLuint tex = info.loadable ? save_preview(info.path) : 0; tex != 0) {
            c.image(tex, pic);
            c.frame(pic, t.size("border.hairline"), t.color("line.subtle"));
        } else {
            c.fill(pic, t.color("surface.sunken"));
            const bool same_scenario = campaign_ && m.scenario == options_.campaign && !m.player.empty();
            const EmblemTexture* mark = info.loadable && same_scenario ? state_mark(m.player, false) : nullptr;
            if (mark != nullptr && mark->texture != 0) {
                const heraldry::Fit f = heraldry::fit_image(mark->width, mark->height, pic_h - 12.0f, pic_h - 12.0f);
                const ui::Rect er{pic.x + (pic.w - f.width) * 0.5f, pic.y + (pic.h - f.height) * 0.5f, f.width, f.height};
                if (const ui::Rgba plate = symbol_plate(m.player); plate.a > 0) c.fill(er, plate);
                c.image(mark->texture, er);
            } else {
                ui::label(c, pic, info.loadable ? "nessuna anteprima" : "—", ui::text_style(c, ui::Face::Ui, "font.xs", "text.secondary", ui::Align::Center));
            }
        }
        const float x = pic.x + pic.w + t.size("space.4");
        const ui::Rect text{x, box.y + t.size("space.2"), box.x + box.w - x - t.size("space.3"), box.h - t.size("space.2") * 2};
        const float l1 = c.line_height(ui::Face::UiBold, t.size("font.md")), l2 = c.line_height(ui::Face::Ui, t.size("font.sm"));
        const std::string title = game::save_title(info);
        const std::string kind = info.loadable ? std::string(game::save_kind_label(game::save_kind(m))) : std::string("non caricabile");
        ui::label(c, ui::Rect{text.x, text.y, text.w, l1}, title + "  ·  " + kind,
                  ui::text_style(c, ui::Face::UiBold, "font.md", info.loadable ? "text.primary" : "status.danger", ui::Align::Start, true));
        std::string line2, line3;
        if (info.loadable) {
            line2 = (m.player_name.empty() ? std::string("Osservatore") : m.player_name) + " · " + game_date_label(m.game_date) + " · " + scenario_title(scenarios_, m.scenario);
            line3 = "Salvato il " + game::local_time_label(m.saved_at);
            if (const std::string played = game::format_play_time(m.play_seconds); !played.empty()) line3 += " · " + played + " di gioco";
            line3 += " · AETERNUM " + (m.game_version.empty() ? std::string("?") : m.game_version);
            if (m.migrated_from != 0) line3 += " · formato " + std::to_string(m.migrated_from) + ", convertito in memoria al caricamento";
            line3 += " · " + game::utf8_path(info.path.filename());
        } else {
            line2 = info.problem;
            line3 = game::utf8_path(info.path.filename()) + (m.game_version.empty() ? std::string() : " · scritto da AETERNUM " + m.game_version);
        }
        ui::label(c, ui::Rect{text.x, text.y + l1, text.w, l2}, line2,
                  ui::text_style(c, ui::Face::Ui, "font.sm", info.loadable ? "text.primary" : "status.danger", ui::Align::Start, true));
        ui::label(c, ui::Rect{text.x, text.y + l1 + l2, text.w, l2}, line3, ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary", ui::Align::Start, true));
        ui::focus_ring(c, id, box);
        ui::TooltipContent tip;
        if (info.loadable) {
            tip.title = "Carica «" + title + "»";
            tip.consequence = shell_.game_in_progress() ? "La partita in corso viene sostituita, dopo una conferma." : "";
        } else {
            tip.reason = info.problem + ". Il file resta nella cartella: non viene cancellato.";
        }
        c.tooltip(id, std::move(tip));
        if (in.triggered() && info.loadable && !busy) {
            if (shell_.game_in_progress() && shell_.scene() == Scene::Map) {
                load_confirm_ = info.path;
                load_confirm_title_ = title;
            } else {
                request_load(info.path, title);
            }
        }
    });
}

// --- the Save page ------------------------------------------------------------------------------------------

void Application::draw_save_page(const ui::Rect& area) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    ui::Rect body = area;
    const ui::TextStyle secondary = ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary");
    const float ch = t.size("control.standard");
    const bool busy = pending_.kind != PendingKind::None;
    if (save_name_.empty() && sim_) {
        const world::Nation* n = campaign_ ? campaign_->nation(sim_->state().player) : nullptr;
        save_name_ = game::suggest_save_name(n ? n->name : std::string(), sim::format_iso(sim_->state().date()));
    }
    const game::NameCheck check = game::check_save_name(save_name_);
    const auto existing = check.ok ? game::find_save_named(saves_, check.name) : std::nullopt;
    std::error_code ec;
    const bool exists = check.ok && (existing.has_value() || fs::exists(game::save_path(saves_dir_, check.name), ec));
    // Name, then the action.
    ui::label(c, ui::take_top(body, c.line_height(ui::Face::UiBold, t.size("font.md")), t.size("space.1")), "Nome del salvataggio",
              ui::text_style(c, ui::Face::UiBold, "font.md", "text.primary"));
    {
        ui::Rect line = ui::take_top(body, ch, t.size("space.2"));
        const std::string label = exists ? "Sostituisci…" : "Salva";
        const float bw = c.text_width(ui::Face::UiBold, t.size("font.md"), label) + t.size("icon.md") + t.size("space.3") * 3 + t.size("space.4") + 8.0f;
        const ui::Rect button = ui::take_right(line, bw, t.size("space.3"));
        ui::TextFieldOptions o;
        o.placeholder = "Un nome per ritrovare la partita";
        o.max_chars = game::kMaxSaveNameChars;
        o.invalid = !check.ok && !save_name_.empty();
        o.enabled = !busy;
        const ui::TextFieldResult typed = ui::text_field(c, "save.name", line, save_name_, o);
        if (typed.changed) save_result_.clear();
        ui::ButtonOptions go = ui::ButtonOptions::of(ui::ButtonStyle::Primary);
        go.enabled = check.ok && !busy;
        go.reason = busy ? "Un'operazione è in corso." : check.reason;
        go.description = exists ? "Esiste già un salvataggio con questo nome: verrà chiesto se sostituirlo." : "Scrive la partita in un file nuovo.";
        go.icon = "game.save";
        if ((ui::button(c, "save.do", label, button, go) || (typed.submitted && check.ok && !busy))) {
            if (exists) {
                save_replace_ = check.name;
                save_replace_confirm_ = true;
            } else {
                request_save(check.name, false);
            }
        }
    }
    {
        // Under the field: why the name is refused, that it exists, or the outcome of the last save.
        std::string note;
        const char* colour = "text.secondary";
        if (!save_name_.empty() && !check.ok) note = check.reason, colour = "status.danger";
        else if (!save_result_.empty()) note = save_result_, colour = save_result_ok_ ? "status.success" : "status.danger";
        else if (exists) note = "Esiste già «" + check.name + "»: salvando verrà chiesto se sostituirlo.", colour = "status.warning";
        else note = "Il file sarà «" + check.name + ".json» nella cartella dei salvataggi.";
        const ui::TextStyle st = ui::text_style(c, ui::Face::Ui, "font.sm", colour);
        (void)ui::paragraph(c, ui::take_top(body, ui::paragraph_height(c, body.w, note, st), t.size("space.4")), note, st);
    }
    // The saves already there: a manual one can be chosen to be replaced (its name goes in the field).
    ui::label(c, ui::take_top(body, c.line_height(ui::Face::UiBold, t.size("font.md")), t.size("space.2")), "Salvataggi esistenti",
              ui::text_style(c, ui::Face::UiBold, "font.md", "text.gold"));
    const float row_h = 56.0f;
    if (saves_.empty()) {
        (void)ui::paragraph(c, body, "Nessuno ancora in " + game::utf8_path(saves_dir_) + ".", secondary);
    } else {
        ui::list(c, "page.save.list", body, static_cast<int>(saves_.size()), row_h, [&](int i, const ui::Rect& row) {
            const sim::SaveInfo& info = saves_[static_cast<std::size_t>(i)];
            const game::SaveKind kind = game::save_kind(info.meta);
            const bool choosable = info.loadable && (kind == game::SaveKind::Manual || kind == game::SaveKind::Script) && !busy;
            const std::string id = "save.existing." + std::to_string(i);
            const ui::Rect box{row.x, row.y + 1.0f, row.w, row.h - 2.0f};
            const ui::Interaction in = c.interact(id, box, choosable);
            const std::string title = game::save_title(info);
            const bool chosen = check.ok && game::find_save_named({info}, check.name).has_value();
            if (chosen || (in.hovered && choosable)) c.fill(box, t.color(chosen ? "surface.secondary" : "surface.raised"), t.size("radius.control"));
            const ui::Rect inner = ui::inset(box, ui::Insets{t.size("space.3"), t.size("space.1"), t.size("space.3"), t.size("space.1")});
            const float l1 = c.line_height(ui::Face::UiBold, t.size("font.md"));
            ui::label(c, ui::Rect{inner.x, inner.y, inner.w, l1}, title + "  ·  " + (info.loadable ? game::save_kind_label(kind) : "non caricabile"),
                      ui::text_style(c, ui::Face::UiBold, "font.md", info.loadable ? (choosable ? "text.primary" : "text.secondary") : "status.danger", ui::Align::Start, true));
            const std::string detail = info.loadable ? (info.meta.player_name.empty() ? std::string("Osservatore") : info.meta.player_name) + " · " +
                                                           game_date_label(info.meta.game_date) + " · salvato il " + game::local_time_label(info.meta.saved_at)
                                                     : info.problem;
            ui::label(c, ui::Rect{inner.x, inner.y + l1, inner.w, inner.h - l1}, detail,
                      ui::text_style(c, ui::Face::Ui, "font.sm", info.loadable ? "text.secondary" : "status.danger", ui::Align::Start, true));
            ui::focus_ring(c, id, box);
            ui::TooltipContent tip;
            if (choosable) {
                tip.title = "Sostituisci «" + title + "»";
                tip.text = "Il nome va nel campo; salvando verrà chiesta conferma.";
            } else {
                tip.reason = !info.loadable ? info.problem + ". Non viene sovrascritto."
                                            : kind == game::SaveKind::Auto ? "I salvataggi automatici si aggiornano da soli, a rotazione."
                                                                            : "Il salvataggio rapido si aggiorna con F5.";
            }
            c.tooltip(id, std::move(tip));
            if (in.triggered() && choosable) {
                save_name_ = info.meta.name.empty() ? game::utf8_path(info.path.stem()) : info.meta.name;
                save_result_.clear();
            }
        });
    }
}

}  // namespace aeternum::app

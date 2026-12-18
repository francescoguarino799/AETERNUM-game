// Saves, loading and scenarios on screen (GUI phase 2.13; docs/reports/gui/PHASE_2_13_SAVE_SYSTEM.md, _LOAD_SYSTEM.md,
// _SCENARIO_SELECTION.md, _UX.md). Everything is drawn with the interface components (src/ui) in the language of the
// menu and the pause: the same column, pages, modals and tokens. The files are written and read by sim/save.cpp; what
// the lists show and the names allowed are game/save_catalog.cpp's. Phase 4.3 (docs/reports/PHASE_4_3_SAVE_UI_REPORT.md):
// the Load page chooses before it acts, and deletes only a save the player chose, after the question (game::delete_save).

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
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

// The file's last write (seconds since 1970, UTC) in the local time of the computer, as the other times of the list.
// Phase 4.4: a file of the autosaves' folder says so in every row and card: a checkpoint, not a save the player named.
std::string kind_text(const sim::SaveInfo& info) {
    if (info.path.parent_path().filename() == fs::path(std::string(game::kAutosaveFolder))) return "checkpoint automatico (cartella autosaves)";
    return game::save_kind_label(game::save_kind(info.meta));
}

std::string modified_label(std::int64_t seconds) {
    const std::time_t t = static_cast<std::time_t>(seconds);
    std::tm utc{};
#if defined(_WIN32)
    gmtime_s(&utc, &t);
#else
    gmtime_r(&t, &utc);
#endif
    char iso[32];
    std::strftime(iso, sizeof iso, "%Y-%m-%dT%H:%M:%SZ", &utc);
    return game::local_time_label(iso);
}

}  // namespace

// --- the list of saves ------------------------------------------------------------------------------------

void Application::refresh_saves() {
    if (scenarios_.empty()) {  // the scenarios' names, for the rows
        geo::IssueLog log;
        scenarios_ = game::list_scenarios(options_.root, log);
    }
    (void)poll_scan_job(!options_.editor_script.empty());  // what the other thread finished first (scripts: waited for)
    // Phase 4.4: the player's folder and the autosaves' one; new or changed files are read on another thread (643 ms for
    // 18 MB were on this one in 4.3) and listed meanwhile as being checked.
    game::SaveScan::Pass pass = save_scan_.list({saves_dir_, game::autosave_dir(saves_dir_)});
    if (!pass.unread.empty() && !scan_job_) {
        scan_job_ = std::async(std::launch::async, [unread = pass.unread, root = options_.root]() { return game::SaveScan::read(unread, root); });
        if (!options_.editor_script.empty() && poll_scan_job(true)) return refresh_saves();  // scripts: the whole list at once, as before 4.4
    }
    std::vector<sim::SaveInfo> out = std::move(pass.listed);
    std::sort(out.begin(), out.end(), [](const sim::SaveInfo& a, const sim::SaveInfo& b) {
        if (a.modified != b.modified) return a.modified > b.modified;  // phase 4.3: last written first
        return a.meta.saved_at != b.meta.saved_at ? a.meta.saved_at > b.meta.saved_at : a.path < b.path;
    });
    saves_ = std::move(out);
    load_rows_ = game::arrange_saves(saves_, load_query_);
}

bool Application::poll_scan_job(bool wait) {
    if (!scan_job_ || (!wait && scan_job_->wait_for(std::chrono::seconds(0)) != std::future_status::ready)) return false;
    const auto t0 = std::chrono::steady_clock::now();
    auto read = scan_job_->get();
    scan_job_.reset();
    const std::size_t count = read.size();
    save_scan_.store(std::move(read));
    std::cout << "catalog: " << count << " file(s) read and checked on another thread" << (wait ? " (waited for)" : "") << ", merged in "
              << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() << " ms" << std::endl;
    return true;
}

// --- operations that take time ------------------------------------------------------------------------------

void Application::request_load(fs::path file, std::string title) {
    if (pending_.kind != PendingKind::None) return;  // one at a time: a second click waits for nothing
    poll_write_job(true);  // a save being written ends before another game replaces this one
    pending_ = Pending{PendingKind::Load, file, std::move(title), false, false, false, {}};
    load_confirm_.clear();
    load_notice_.clear();
    std::cout << "load requested: " << game::utf8_path(file.filename()) << std::endl;
}

void Application::request_save(const std::string& name, bool replace, const game::FileVersion& expect) {
    if (pending_.kind != PendingKind::None) return;
    pending_ = Pending{PendingKind::Save, {}, name, replace, false, false, {}};
    // Phase 4.9: a replacement is for the file the question was about; a new save expects no file. Checked when written.
    pending_.expect = replace ? expect : game::FileVersion{};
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
            const game::FileVersion version = game::file_version(file);  // phase 4.9B: before reading, by its bytes
            auto sim = sim::load_save(file, root, e, warnings, &meta);
            return std::make_tuple(std::move(sim), meta, std::move(warnings), e, version);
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
        save_result_ = "Esiste già «" + check.name + "»: niente è stato sovrascritto. Salva di nuovo per decidere se sovrascriverlo.";
        refresh_saves();
        return;
    }
    if (start_save_job(game::save_path(saves_dir_, check.name), game::SaveKind::Manual, check.name, error, p.expect)) {
        pending_ = p;  // "in corso" stays until the file is written and verified (poll_write_job)
        pending_.writing = true;
        return;
    }
    save_result_ok_ = false;
    save_result_ = "Salvataggio non riuscito: " + error + ".";
    op_error_title_ = "Salvataggio non riuscito";
    op_error_ = error + (error.find("precedente") == std::string::npos ? ". Il salvataggio precedente con lo stesso nome, se c'era, è intatto." : ".");
    std::cout << "save failed: " << error << std::endl;
    refresh_saves();
}

bool Application::start_save_job(const fs::path& file, game::SaveKind kind, const std::string& name, std::string& error, std::optional<game::FileVersion> expect) {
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
    job.file = file;
    job.kind = kind;
    if (kind == game::SaveKind::Auto) job.stream = autosave_stream_;
    job.name = name;
    job.campaign_id = meta.campaign.id;
    job.campaign_name = meta.campaign.name;
    job.date = sim::format_it(sim_->state().date());
    if (!render_save_preview(job.preview, job.preview_w, job.preview_h)) job.preview.clear();
    job.started = std::chrono::steady_clock::now();
    // Phase 4.4: an autosave is also loaded back on that thread, then its stream rotated (game::write_autosave).
    job.result = std::async(std::launch::async, [snapshot = std::move(snapshot), meta, file = job.file, stream = job.stream,
                                                 copies = prefs_.autosave_copies, root = options_.root, expect]() {
        if (!stream.empty()) {
            game::SaveWriteResult a = game::write_autosave(*snapshot, meta, file, stream, copies, root);
            a.checksum = snapshot->checksum();
            return a;
        }
        game::SaveWriteResult r;
        const auto t = std::chrono::steady_clock::now();
        const auto text = sim::save_text(*snapshot, meta, r.error);
        // Phase 4.9/4.9B: under the folder's lock, the file must still be the one this session knows (another session may
        // have written it, even while a question was open); otherwise nothing is written and it stays as it was.
        r.ok = text && game::write_save_guarded(*text, file, expect, r.version, r.error);
        r.checksum = snapshot->checksum();
        r.write_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
        return r;
    });
    write_job_ = std::move(job);
    return true;
}

void Application::poll_write_job(bool wait) {
    if (!write_job_) return;
    if (!wait && write_job_->result.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    WriteJob job = std::move(*write_job_);
    write_job_.reset();
    const game::SaveWriteResult result = job.result.get();
    const bool ok = result.ok;
    const std::string& error = result.error;
    const double write_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - job.started).count();
    const bool picture = ok && !job.preview.empty() && write_preview_file(job.file, std::move(job.preview), job.preview_w, job.preview_h);
    if (ok && job.stream.empty()) known_versions_[job.file] = result.version;  // phase 4.9: the file as this session wrote it
    if (ok) {  // phase 4.9B: the game as this save holds it (the game may have gone on since the snapshot: the checksum says)
        saved_checksum_ = result.checksum;
        saved_date_ = job.date;
    }
    // Phase 4.9: any save of this campaign (autosaves too) carrying its current name makes a rename permanent.
    if (ok && job.campaign_id == campaign_identity_.id && job.campaign_name == campaign_identity_.name) campaign_name_unsaved_ = campaign_name_provisional_ = false;
    if (ok)
        std::cout << "saved " << game::utf8_path(job.file) << " (" << game::save_kind_label(job.kind) << ", snapshot " << static_cast<int>(job.snapshot_ms)
                  << " ms on the game's thread, built, written and verified in " << static_cast<int>(write_ms) << " ms on another" << (picture ? ", preview" : ", no preview")
                  << ")" << std::endl;
    else
        std::cout << "save failed: " << game::utf8_path(job.file.filename()) << ": " << error << std::endl;
    if (!job.stream.empty()) {  // phase 4.4: the autosave's own report, then the stream's marker
        std::cout << "autosave: write " << static_cast<int>(result.write_ms) << " ms, loaded back " << static_cast<int>(result.verify_ms) << " ms, rotation "
                  << static_cast<int>(result.rotate_ms) << " ms, " << result.rotation.deleted.size() << " old file(s) removed" << std::endl;
        for (const std::string& e : result.rotation.errors) std::cout << "autosave: rotation kept a file: " << e << std::endl;
        if (ok) {
            autosave_last_date_ = job.date;
            autosave_error_.clear();
            if (job.stream == autosave_stream_) {
                session_.last_autosave = game::utf8_path(job.file.filename());
                if (const auto n = game::parse_autosave_name(session_.last_autosave)) session_.last_sequence = n->sequence;
                write_marker();
            }
        } else {
            autosave_error_ = error;  // the last valid autosave and the marker stay as they were
        }
    }
    const bool manual = pending_.kind == PendingKind::Save && pending_.writing;
    switch (job.kind) {
        case game::SaveKind::Auto: notify(ok ? "Salvataggio automatico: " + job.date : "Salvataggio automatico non riuscito: " + error); break;
        case game::SaveKind::Quick:
            notify(ok ? std::string("Partita salvata: salvataggio rapido (F9 per riprenderlo)") : "Salvataggio rapido non riuscito: " + error);
            if (!ok) {  // phase 4.9B: said in a window, not only a toast (a refused overwrite must be seen)
                op_error_title_ = "Salvataggio rapido non riuscito";
                op_error_ = error + (error.find("precedente") == std::string::npos && error.find("non è stato sovrascritto") == std::string::npos
                                         ? ". Il salvataggio rapido precedente, se c'era, è intatto."
                                         : ".");
            }
            break;
        default:
            if (ok) notify("Partita salvata: «" + job.name + "»");
            break;
    }
    // Phase 4.9B: "Salva" of the exit question: the game is left only once its save is in place.
    bool exit_failed = false;
    if (manual && exit_question_ && exit_question_->saving) {
        const ExitIntent intent = exit_question_->intent;
        exit_question_.reset();
        if (ok) {
            pending_ = Pending{};
            save_result_ok_ = true;
            save_result_ = "Salvataggio completato: «" + job.name + "».";
            std::cout << "exit: saved as " << game::utf8_path(job.file.filename()) << ", now leaving" << std::endl;
            leave(intent);
            return;
        }
        std::cout << "exit: the save failed, the game stays open: " << error << std::endl;
        exit_failed = true;
    }
    if (manual) {
        pending_ = Pending{};
        save_result_ok_ = ok;
        save_result_ = ok ? "Salvataggio completato: «" + job.name + "», file «" + game::utf8_path(job.file.filename()) + "»." : "Salvataggio non riuscito: " + error + ".";
        if (!ok) {
            op_error_title_ = "Salvataggio non riuscito";
            // The writer's words already say it when the previous file was there (phase 4.9: not twice).
            op_error_ = error + (error.find("precedente") == std::string::npos && error.find("non è stato sovrascritto") == std::string::npos
                                     ? ". Il salvataggio precedente con lo stesso nome, se c'era, è intatto."
                                     : ".");
            if (exit_failed) op_error_ += " Il gioco non è stato chiuso: la partita è aperta com'era, niente è andato perso.";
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
    auto [loaded, meta, warnings, error, version] = job.result.get();
    const double read_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - job.started).count();
    pending_ = Pending{};
    const bool from_start = shell_.scene() == Scene::Start;
    const auto t1 = std::chrono::steady_clock::now();
    // Phase 4.1: a game that reads but does not install (finish_load) fails as one that does not read: nothing replaced.
    if (loaded && !finish_load(std::move(*loaded), meta, std::move(warnings), job.file, error, version)) loaded.reset();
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
    if (pending_.kind != PendingKind::None) return;
    if (!load_confirm_.empty()) {
        const ui::ConfirmResult r = ui::confirm(c, "load.confirm", "Caricare «" + load_confirm_title_ + "»?",
                                                "Caricare questo salvataggio sostituirà la partita attualmente in corso. Le modifiche non salvate andranno perse.",
                                                "Carica", "Annulla");
        if (r == ui::ConfirmResult::Confirm) request_load(load_confirm_, load_confirm_title_);
        else if (r == ui::ConfirmResult::Cancel) load_confirm_.clear();
        return;
    }
    if (delete_confirm_.empty()) return;
    // Phase 4.3: the file named, what it holds, and that it cannot be undone. "Annulla" is the default answer.
    std::string detail;
    for (const sim::SaveInfo& s : saves_) {
        if (s.path != delete_confirm_) continue;
        if (!s.meta.player_name.empty() || !s.meta.game_date.empty())
            detail = " (" + (s.meta.player_name.empty() ? std::string("Osservatore") : s.meta.player_name) +
                     (s.meta.game_date.empty() ? std::string() : ", " + game_date_label(s.meta.game_date)) + ")";
        if (s.modified > 0) detail += ", modificato il " + modified_label(s.modified) + ",";
    }
    const std::string file = game::utf8_path(delete_confirm_.filename());
    const ui::ConfirmResult r = ui::confirm(c, "load.delete", "Eliminare «" + delete_confirm_title_ + "»?",
                                            "Il file «" + file + "»" + detail + " viene eliminato dalla cartella dei salvataggi. L'operazione non si può annullare. "
                                            "La copia .bak e l'anteprima, se ci sono, restano.",
                                            "Elimina", "Annulla");
    if (r == ui::ConfirmResult::Cancel) {
        delete_confirm_.clear();
        return;
    }
    if (r != ui::ConfirmResult::Confirm) return;
    std::string error;
    const fs::path folder = delete_confirm_.parent_path() == game::autosave_dir(saves_dir_) ? game::autosave_dir(saves_dir_) : saves_dir_;
    if (game::delete_save(folder, delete_confirm_, error)) {
        std::cout << "save deleted: " << file << std::endl;
        load_notice_ = "Eliminato «" + file + "».";
        notify("Salvataggio eliminato: «" + delete_confirm_title_ + "»");
    } else {
        std::cout << "delete refused: " << error << std::endl;
        op_error_title_ = "Eliminazione non riuscita";
        op_error_ = error + ".";
        play_cue("ui.error");
    }
    delete_confirm_.clear();
    refresh_saves();
}

// Phase 4.4: the previous session did not close regularly and left an autosave that reads. Nothing loads without an
// answer; the load is the player's own (request_load: sim::load_save, migrations, complete_load).
void Application::draw_recovery(ui::Context& c) {
    if (!recovery_ || !recovery_->offer || pending_.kind != PendingKind::None || !load_confirm_.empty() || !delete_confirm_.empty()) return;
    const game::RecoveryOffer& o = *recovery_->offer;
    const sim::SaveMeta& m = o.info.meta;
    const game::Compatibility compat = game::save_compatibility(o.info);
    std::string body = "Campagna: " + game::campaign_display_name(m, scenario_title(scenarios_, m.scenario)) + ". Nazione: " + (m.player_name.empty() ? std::string("Osservatore") : m.player_name) + ". Data di gioco: " + game_date_label(m.game_date) +
                       ". Scenario: " + (m.scenario.empty() ? std::string("non indicato") : scenario_title(scenarios_, m.scenario)) + ".";
    if (o.info.modified > 0) {
        const auto ago = std::chrono::duration_cast<std::chrono::minutes>(std::chrono::system_clock::now().time_since_epoch()).count() - o.info.modified / 60;
        body += " Ultimo salvataggio automatico: " + modified_label(o.info.modified);
        if (ago >= 0) body += " (" + (ago < 60 ? std::to_string(ago) + " min fa" : ago < 48 * 60 ? std::to_string(ago / 60) + " h fa" : std::to_string(ago / 1440) + " giorni fa") + ", secondo la data del file)";
        body += ".";
    }
    body += " Formato " + std::to_string(compat.format) + ": " + compat.label + ".";
    if (o.fell_back)
        body += " Attenzione: l'ultimo salvataggio automatico («" + o.newest + "») non si può caricare (" + o.newest_problem +
                "). Viene proposto quello precedente: la partita riprende dal " + game_date_label(m.game_date) + ".";
    for (const std::string& w : compat.warnings) body += " Avviso: " + w + ".";
    body += " File «" + game::utf8_path(o.file.filename()) + "», cartella dei salvataggi automatici. Niente viene caricato senza la tua scelta.";
    const ui::ConfirmResult r = ui::confirm(c, "recovery", "Recuperare la partita precedente?", body, "Recupera partita", "Ignora e continua", false, "Visualizza salvataggi");
    if (r == ui::ConfirmResult::None) return;
    const char* answer = r == ui::ConfirmResult::Confirm ? "recover" : r == ui::ConfirmResult::Cancel ? "ignore" : "view saves";
    std::cout << "recovery: " << answer << " (" << game::utf8_path(o.file.filename()) << ")" << std::endl;
    const fs::path file = o.file;
    const std::string title = "Recupero: " + game::save_title(o.info);
    recovery_.reset();
    session_.pending_recovery.clear();  // answered: not asked again (the files stay, in the list)
    write_marker();
    if (r == ui::ConfirmResult::Confirm) {
        request_load(file, title);
    } else if (r == ui::ConfirmResult::Extra) {
        load_query_.filter = game::SaveFilter::Automatic;
        load_selected_ = file;
        open_menu_page(Page::Load);
    }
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
    const std::uint64_t stamp = game::file_stamp(p);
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
    if (shell_.top() != Page::Scenarios || !renderer_ || !world_ || !projection_) return;
    // Phase 4.6: the card open in the catalog, once its data passed the check.
    const world::CatalogEntry* entry = catalog_.find(catalog_selected_);
    if (entry == nullptr || entry->technical != world::TechnicalStatus::Loadable || scenario_previews_.contains(entry->id)) return;
    const struct { std::string id; } s{entry->id};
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
    // Phase 4.6: the catalog from the manifests alone; a scenario's data are read when its card is opened.
    const auto t0 = std::chrono::steady_clock::now();
    catalog_ = world::ScenarioCatalog::scan(options_.root);
    for (const world::ScenarioFinding& f : catalog_.findings) std::cerr << "catalog: " << f.message << "\n";
    scenarios_for_new_game_ = new_game;
    catalog_query_ = {};
    catalog_period_ = catalog_filter_ = catalog_sort_ = 0;
    refresh_catalog_rows();
    // The scenario of the last game, otherwise the first row (the earliest).
    std::string first = catalog_rows_.empty() ? std::string{} : catalog_rows_.front()->id;
    if (const world::CatalogEntry* e = catalog_.find(options_.campaign); e && e->playability() != world::Playability::Unavailable) first = e->id;
    std::cout << "catalog: " << catalog_.entries.size() << " scenario(s) from their manifests in "
              << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() << " ms" << std::endl;
    open_menu_page(Page::Scenarios);
    if (!first.empty()) catalog_select(first);
}

void Application::refresh_catalog_rows() {
    static constexpr std::array<std::pair<int, int>, 5> kPeriods{{{0, 0}, {1400, 1499}, {1500, 1599}, {1600, 1699}, {1700, 1821}}};
    catalog_query_.sort = catalog_sort_ == 0 ? world::CatalogSort::Date : world::CatalogSort::Name;
    catalog_query_.filter = static_cast<world::CatalogFilter>(std::clamp(catalog_filter_, 0, 3));
    const auto [from, to] = kPeriods[static_cast<std::size_t>(std::clamp(catalog_period_, 0, 4))];
    catalog_query_.from_year = from;
    catalog_query_.to_year = to;
    catalog_rows_ = catalog_.query(catalog_query_);
}

void Application::catalog_select(const std::string& id) {
    world::CatalogEntry* e = catalog_.find(id);
    if (e == nullptr) return;
    catalog_selected_ = id;
    if (!e->validation && world_) {  // opening the card: the data are read and checked once, the result kept in the entry
        const auto t0 = std::chrono::steady_clock::now();
        const std::vector<std::string> units = sim::unit_type_ids(engine_);
        world::validate_entry(*e, options_.root, *world_, units.empty() ? nullptr : &units);
        std::cout << "catalog: card of " << id << " (" << world::technical_label(e->technical) << ") in "
                  << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() << " ms" << std::endl;
    }
    if (ui_) ui_->focus().set("scenario.row." + id, false);
}

void Application::draw_scenarios_page(const ui::Rect& area) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    ui::Rect body = area;
    const ui::TextStyle secondary = ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary");
    const std::string intro = scenarios_for_new_game_ ? "Nuova partita · passo 1 di 2: lo scenario, cioè la data e il mondo da cui si parte. Poi la nazione."
                                                      : "Gli scenari presenti nei dati del gioco, letti dai loro manifesti.";
    const ui::Rect intro_box = ui::take_top(body, ui::paragraph_height(c, body.w, intro, secondary), t.size("space.3"));
    (void)ui::paragraph(c, intro_box, intro, secondary);

    // Search, order, period, what to show.
    const float bh = t.size("control.standard"), gap = t.size("space.3");
    {
        ui::Rect row = ui::take_top(body, bh, t.size("space.4"));
        const float cw = std::clamp(row.w * 0.2f, 190.0f, 230.0f);  // phase 4.7: "Tutti i periodi" whole at 1280x720
        const ui::Rect show = ui::take_right(row, cw + 30.0f, gap);
        const ui::Rect period = ui::take_right(row, cw, gap);
        const ui::Rect order = ui::take_right(row, std::clamp(row.w * 0.15f, 150.0f, 190.0f), gap);
        ui::TextFieldOptions to;
        to.placeholder = "Cerca per nome";
        to.max_chars = 40;
        bool changed = ui::text_field(c, "scenario.search", row, catalog_query_.text, to).changed;
        static const std::vector<std::string> kOrders{"Per data", "Per nome"};
        static const std::vector<std::string> kPeriodNames{"Tutti i periodi", "1400–1499", "1500–1599", "1600–1699", "1700–1821"};
        static const std::vector<std::string> kShow{"Tutti gli scenari", "Solo giocabili", "Solo storici", "Dimostrativi e sperimentali"};
        changed |= ui::choice(c, "scenario.sort", order, kOrders, catalog_sort_);
        changed |= ui::choice(c, "scenario.period", period, kPeriodNames, catalog_period_);
        changed |= ui::choice(c, "scenario.filter", show, kShow, catalog_filter_);
        if (changed) refresh_catalog_rows();
    }

    const world::CatalogEntry* sel = catalog_.find(catalog_selected_);
    // The action of the page, bottom right, on the row of "Indietro" (drawn by the page under this area).
    const ui::Rect actions{area.x, area.y + area.h + t.size("space.3"), area.w, t.size("control.standard")};
    {
        std::string why;
        const auto choice = sel ? world::select_scenario(*sel, why) : std::nullopt;
        ui::ButtonOptions go = ui::ButtonOptions::of(ui::ButtonStyle::Primary);
        go.enabled = choice.has_value();
        go.reason = sel ? "Non si può scegliere: " + why : "Nessuno scenario scelto.";
        go.description = sel ? "Sceglie «" + sel->name() + "» e apre la sua mappa per scegliere la nazione." : std::string{};
        const std::string label = "Scegli la nazione";
        const float bw = c.text_width(ui::Face::UiBold, t.size("font.md"), label) + t.size("space.4") * 2 + 8.0f;
        if (ui::button(c, "scenario.next", label, ui::Rect{actions.x + actions.w - bw, actions.y, bw, actions.h}, go) && choice) {
            // Phase 4.6: what is chosen goes to the next step (the start screen, until the nation's choice of phase 4.7).
            scenario_selection_ = *choice;
            std::cout << "scenario chosen: " << choice->id << " (data v" << choice->data_version << ", " << choice->start_date << ", "
                      << choice->content_sha256.substr(0, 12) << ")" << std::endl;
            start_from_scenarios_ = true;
            open_start_screen(-2);
            return;
        }
    }

    if (catalog_.entries.empty()) {
        (void)ui::paragraph(c, body, "Nessuno scenario con un manifesto in data/campaigns.", ui::text_style(c, ui::Face::UiBold, "font.lg", "status.warning"));
        return;
    }
    // The list on the left, the card of the scenario chosen on the right (one below the other when narrow).
    const bool wide = body.w >= 860.0f;
    // Phase 4.7: narrow (1280x720 and below), compact rows of two lines and a list as tall as its rows (up to half the
    // page): at 4.6 the list showed one and a half rows there, and the third scenario was out of sight.
    const float row_h = wide ? 78.0f : 56.0f;
    const float label_h = c.line_height(ui::Face::Ui, t.size("font.sm")) + t.size("space.2");
    const float rows_h = static_cast<float>(std::max<std::size_t>(1, catalog_rows_.size())) * row_h + label_h + 4.0f;
    ui::Rect list_area = wide ? ui::take_left(body, std::floor(body.w * 0.36f), t.size("space.6")) : ui::take_top(body, std::min(body.h * 0.5f, rows_h), t.size("space.4"));
    const std::string counted = std::to_string(catalog_rows_.size()) + " di " + std::to_string(catalog_.entries.size()) + " scenari";
    ui::label(c, ui::take_top(list_area, c.line_height(ui::Face::Ui, t.size("font.sm")), t.size("space.2")), counted, secondary);
    c.fill(list_area, t.color("surface.sunken"), t.size("radius.control"));
    if (catalog_rows_.empty())
        ui::label(c, ui::inset(list_area, ui::Insets{t.size("space.4"), t.size("space.4"), t.size("space.4"), t.size("space.4")}),
                  "Nessuno scenario corrisponde alla ricerca o ai filtri.", secondary);
    ui::list(c, "page.scenarios.list", list_area, static_cast<int>(catalog_rows_.size()), row_h, [&](int i, const ui::Rect& row) {
        const world::CatalogEntry& s = *catalog_rows_[static_cast<std::size_t>(i)];
        const std::string id = "scenario.row." + s.id;
        const ui::Rect box{row.x, row.y + 1.0f, row.w, row.h - 2.0f};
        const ui::Interaction in = c.interact(id, box);
        const bool on = s.id == catalog_selected_;
        const world::Playability p = s.playability();
        const bool usable = p != world::Playability::Unavailable;
        if (on || in.hovered) c.fill(box, t.color(on ? "surface.secondary" : "button.secondary.hover"), t.size("radius.control"));
        if (on) c.fill(ui::Rect{box.x, box.y + 6.0f, 3.0f, box.h - 12.0f}, t.color("accent.gold"));
        const ui::Rect inner = ui::inset(box, ui::Insets{t.size("space.4"), t.size("space.2"), t.size("space.4"), t.size("space.2")});
        const float lh = c.line_height(ui::Face::Historic, t.size("font.lg"), "title");
        const float ls = c.line_height(ui::Face::Ui, t.size("font.sm"));
        ui::label(c, ui::Rect{inner.x, inner.y, inner.w, lh}, s.name(),
                  ui::TextStyle{ui::Face::Historic, t.size("font.lg"), t.color(usable ? (on ? "text.gold" : "text.primary") : "text.disabled"), ui::Align::Start, true});
        const std::string where = s.manifest && !s.manifest->region.empty() ? " · " + s.manifest->region : std::string{};
        const std::string date = s.manifest ? world::start_date_label(*s.manifest) : std::string("manifesto non leggibile");
        // Playability in its colour; the kind beside it in words, so a demonstration never passes for history.
        const char* tone = p == world::Playability::Available ? "status.success" : p == world::Playability::AvailableWithWarnings ? "status.warning"
                           : p == world::Playability::Unavailable                                          ? "status.danger" : "status.info";
        const std::string kind = s.manifest && s.manifest->kind != "historical" ? std::string(world::kind_label(s.manifest->kind)) + " · " : std::string{};
        const std::string tech = s.technical == world::TechnicalStatus::Unchecked ? " · da verificare" : std::string{};
        if (wide) {
            ui::label(c, ui::Rect{inner.x, inner.y + lh, inner.w, ls}, date + where, ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary", ui::Align::Start, true));
            ui::label(c, ui::Rect{inner.x, inner.y + lh + ls, inner.w, ls}, kind + std::string(world::playability_label(p)) + tech,
                      ui::text_style(c, ui::Face::UiBold, "font.sm", tone, ui::Align::Start, true));
        } else {  // one line: the date, then the kind and playability in its colour
            const float dw = std::min(inner.w * 0.45f, c.text_width(ui::Face::Ui, t.size("font.sm"), date + " · ") + 2.0f);
            ui::label(c, ui::Rect{inner.x, inner.y + lh, dw, ls}, date + " · ", ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary", ui::Align::Start, true));
            ui::label(c, ui::Rect{inner.x + dw, inner.y + lh, inner.w - dw, ls}, kind + std::string(world::playability_label(p)) + tech,
                      ui::text_style(c, ui::Face::UiBold, "font.sm", tone, ui::Align::Start, true));
        }
        ui::focus_ring(c, id, box);
        if (in.triggered() && !on) catalog_select(s.id);
        if (in.focused && c.focus().visible()) {
            const int n = static_cast<int>(catalog_rows_.size());
            const int to = c.key(ui::Key::Down) ? std::min(i + 1, n - 1) : c.key(ui::Key::Up) ? std::max(i - 1, 0) : i;
            if (to != i) catalog_select(catalog_rows_[static_cast<std::size_t>(to)]->id);
        }
    });
    if (sel == nullptr) return;
    draw_scenario_card(*sel, body);
}

void Application::draw_scenario_card(const world::CatalogEntry& sel, const ui::Rect& body) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    const ui::TextStyle key_style = ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary");
    const ui::TextStyle value_style = ui::text_style(c, ui::Face::Ui, "font.md", "text.primary");
    const ui::TextStyle head_style = ui::text_style(c, ui::Face::UiBold, "font.md", "text.gold");
    const world::ScenarioManifest* m = sel.manifest ? &*sel.manifest : nullptr;
    const auto or_missing = [](const std::string& s) { return s.empty() ? std::string("non indicato nel manifesto") : s; };
    const bool checked = sel.validation.has_value() && sel.technical == world::TechnicalStatus::Loadable;
    const std::string sha = sel.content_sha256.empty() ? std::string{} : ", contenuto " + sel.content_sha256.substr(0, 12);
    std::vector<std::pair<std::string, std::string>> rows;
    if (m) {
        const std::string precision = m->date_precision == "day" ? "" : m->date_precision == "month" ? " (precisione: mese)" : " (precisione: anno)";
        rows = {
            {"Data iniziale", world::start_date_label(*m) + precision},
            {"Periodo", or_missing(m->period)},
            {"Area", or_missing(m->region)},
            {"Tipo", std::string(world::kind_label(m->kind)) + (m->kind == "demo" ? ": dati di prova, non uno scenario storico" : "")},
            {"Giocabilità", std::string(world::playability_label(sel.playability()))},
            {"Stato tecnico", std::string(world::technical_label(sel.technical))},
            {"Qualità storica", std::string(world::historical_label(sel.historical())) + (m->status == "reviewed" ? "" : ", nessuna attribuzione rivista da una persona")},
            {"Stati", checked ? std::to_string(sel.states) + " nei dati" : m->declared_states ? std::to_string(*m->declared_states) + " secondo il manifesto, da verificare" : "non indicato nel manifesto"},
            {"Province", checked ? std::to_string(sel.provinces) + " nei dati" : m->declared_provinces ? std::to_string(*m->declared_provinces) + " secondo il manifesto, da verificare" : "non indicato nel manifesto"},
            {"Identificativo", sel.id},
            {"Versione", "schema " + std::to_string(m->schema) + ", dati v" + std::to_string(m->data_version) + sha},
        };
    } else {
        rows = {{"Identificativo", sel.id}, {"Stato tecnico", std::string(world::technical_label(sel.technical))}};
    }
    // The sections below the table: text the manifest gives, and what the check found.
    std::vector<std::pair<std::string, std::string>> sections;
    if (m) {
        if (!m->summary.empty() || !m->description.empty()) sections.push_back({"Descrizione", m->summary.empty() ? m->description : m->summary + "\n\n" + m->description});
        sections.push_back({"Copertura dei dati", or_missing(m->coverage)});
        std::string src;
        for (const std::string& s : m->sources) src += (src.empty() ? "" : "\n") + ("· " + s);
        sections.push_back({"Fonti principali", src.empty() ? std::string("nessuna fonte indicata nel manifesto") : src});
        if (!m->provenance.empty()) sections.push_back({"Provenienza", m->provenance});
        std::string lim;
        for (const std::string& l : m->limitations) lim += (lim.empty() ? "" : "\n") + ("· " + l);
        sections.push_back({"Limitazioni dichiarate", lim.empty() ? std::string("nessuna dichiarata") : lim});
    }
    std::string check;
    if (!sel.validation) {
        check = "Non ancora verificato.";
    } else {
        const world::ScenarioReport& r = *sel.validation;
        check = std::to_string(r.count(world::ScenarioSeverity::Error)) + " errori, " + std::to_string(r.count(world::ScenarioSeverity::Warning)) + " avvisi, " +
                std::to_string(r.count(world::ScenarioSeverity::Info)) + " informazioni.";
        std::size_t shown = 0;
        for (const world::ScenarioFinding& f : r.findings) {
            if (f.code == "scenario.limitation" || f.code == "scenario.module_rules") continue;  // already said above
            if (++shown > 14) break;
            const char* tag = f.severity == world::ScenarioSeverity::Error ? "Errore: " : f.severity == world::ScenarioSeverity::Warning ? "Avviso: " : "";
            const std::string msg = f.message.substr(f.message.find(": ") == std::string::npos ? 0 : f.message.find(": ") + 2);
            check += "\n· " + std::string(tag) + msg;
        }
    }
    sections.push_back({"Verifica dei dati", check});

    const float view_w = ui::scroll_view_width(body.w);
    const bool wide = view_w >= 640.0f;
    const float preview_w = wide ? std::floor(view_w * 0.46f) : view_w, preview_h = std::floor(preview_w * 9.0f / 16.0f);
    const float table_w = wide ? view_w - preview_w - t.size("space.6") : view_w;
    const float key_w = std::min(130.0f, table_w * 0.34f), val_w = table_w - key_w - t.size("space.3");
    const float lmd = c.line_height(ui::Face::Ui, t.size("font.md"));
    const float title_h = c.line_height(ui::Face::Historic, t.size("font.xl"), "title");
    const std::string subtitle = m ? m->subtitle : std::string{};
    const float sub_h = subtitle.empty() ? 0.0f : ui::paragraph_height(c, view_w, subtitle, key_style);
    float table_h = 0;
    for (const auto& [k, v] : rows) table_h += std::max(ui::paragraph_height(c, val_w, v, value_style), lmd) + t.size("space.2");
    float sections_h = 0;
    for (const auto& [k, v] : sections) sections_h += lmd + t.size("space.2") + ui::paragraph_height(c, view_w, v, value_style) + t.size("space.5");
    const float top_h = wide ? std::max(preview_h + 22.0f, table_h) : preview_h + 22.0f + t.size("space.4") + table_h;
    const float card_h = title_h + sub_h + t.size("space.4") + top_h + t.size("space.5") + sections_h;
    const ui::Scroll scroll = ui::begin_scroll(c, "page.scenarios.card", body, card_h);
    const ui::Rect view = scroll.view;
    float y = view.y - scroll.offset;
    ui::label(c, ui::Rect{view.x, y, view.w, title_h}, sel.name(), ui::TextStyle{ui::Face::Historic, t.size("font.xl"), t.color("text.gold"), ui::Align::Start, true});
    y += title_h;
    if (!subtitle.empty()) y += ui::paragraph(c, ui::Rect{view.x, y, view.w, sub_h}, subtitle, key_style);
    y += t.size("space.4");
    const ui::Rect pic{view.x, y, preview_w, preview_h};
    const auto tex = scenario_previews_.find(sel.id);
    if (tex != scenario_previews_.end() && tex->second != 0) {
        c.image(tex->second, pic);
        c.frame(pic, t.size("border.hairline"), t.color("line.subtle"));
    } else {
        c.fill(pic, t.color("surface.sunken"));
        ui::label(c, pic, checked ? "Mappa in preparazione…" : "Nessuna mappa: lo scenario non si carica", ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary", ui::Align::Center));
    }
    ui::label(c, ui::Rect{pic.x, pic.y + pic.h + 4.0f, pic.w, 18.0f}, "La mappa politica dei dati dello scenario, alla data iniziale.", key_style);
    float ty = wide ? y : y + preview_h + 22.0f + t.size("space.4");
    const float tx = wide ? view.x + preview_w + t.size("space.6") : view.x;
    for (const auto& [k, v] : rows) {
        const float h = std::max(ui::paragraph_height(c, val_w, v, value_style), lmd);
        ui::label(c, ui::Rect{tx, ty, key_w, lmd}, k, key_style);
        (void)ui::paragraph(c, ui::Rect{tx + key_w + t.size("space.3"), ty, val_w, h}, v, value_style);
        ty += h + t.size("space.2");
    }
    y = (wide ? std::max(y + preview_h + 22.0f, ty) : ty) + t.size("space.5");
    for (const auto& [k, v] : sections) {
        ui::label(c, ui::Rect{view.x, y, view.w, lmd}, k, head_style);
        y += lmd + t.size("space.2");
        y += ui::paragraph(c, ui::Rect{view.x, y, view.w, view.h}, v, value_style) + t.size("space.5");
    }
    ui::end_scroll(c, scroll);
}

// --- the Load page -------------------------------------------------------------------------------------------
// Phase 4.3: the list on one side, the card of the save chosen on the other. A click (or Up/Down) only chooses; "Carica"
// and "Elimina" act, each after its question when one is due.

void Application::ask_load(const sim::SaveInfo& info) {
    if (!info.loadable || pending_.kind != PendingKind::None) return;
    if (shell_.game_in_progress()) {
        load_confirm_ = info.path;
        load_confirm_title_ = game::save_title(info);
    } else {
        request_load(info.path, game::save_title(info));
    }
}

void Application::draw_load_page(const ui::Rect& area) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    ui::Rect body = area;
    // Search, order and kind: on one line when there is room.
    const float ch = t.size("control.standard");
    const std::vector<std::string> orders = {"Più recenti", "Per scenario", "Per nazione", "Per nome", "Per data di gioco", "Per dimensione"};
    {
        ui::Rect bar = ui::take_top(body, ch, t.size("space.3"));
        const bool one_line = bar.w >= 640.0f;
        const float choice_w = one_line ? std::min(210.0f, bar.w * 0.25f) : (bar.w - t.size("space.3")) * 0.5f;
        ui::Rect search = bar;
        int filter = static_cast<int>(load_query_.filter), sort = static_cast<int>(load_query_.sort);
        ui::Rect order, kind;
        if (one_line) {
            kind = ui::take_right(search, choice_w, t.size("space.3"));
            order = ui::take_right(search, choice_w, t.size("space.3"));
        } else {
            ui::Rect second = ui::take_top(body, ch, t.size("space.3"));
            order = ui::take_left(second, choice_w, t.size("space.3"));
            kind = second;
        }
        if (ui::choice(c, "load.sort", order, orders, sort)) load_query_.sort = static_cast<game::SaveSort>(sort);
        if (ui::choice(c, "load.filter", kind, {"Tutti", "Manuali", "Automatici"}, filter)) load_query_.filter = static_cast<game::SaveFilter>(filter);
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
        if (broken > 0) count += ", " + std::to_string(broken) + " non caricabil" + (broken == 1 ? "e" : "i") + " (in fondo, mai cancellat" + (broken == 1 ? "o" : "i") + " da soli)";
        if (load_rows_.size() != saves_.size()) count += " · " + std::to_string(load_rows_.size()) + " mostrati";
        // Phase 2.14: one line; the folder, often long, is cut with «…» and given whole in the tooltip.
        const ui::Rect line = ui::take_top(body, c.line_height(ui::Face::Ui, t.size("font.sm")), t.size("space.2"));
        ui::label(c, line, count + " · cartella " + game::utf8_path(saves_dir_), ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary", ui::Align::Start, true), "load.count");
        ui::TooltipContent folder;
        folder.title = "Cartella dei salvataggi";
        folder.text = game::utf8_path(saves_dir_);
        c.tooltip("load.count", std::move(folder));
    }
    if (!load_notice_.empty()) {
        const ui::TextStyle st = ui::text_style(c, ui::Face::Ui, "font.sm", "status.success");
        (void)ui::paragraph(c, ui::take_top(body, ui::paragraph_height(c, body.w, load_notice_, st), t.size("space.2")), load_notice_, st);
    }
    if (saves_.empty() || load_rows_.empty()) {
        // The empty state: what to do to have one, not an empty frame.
        load_selected_.clear();
        const float w = std::min(body.w, 620.0f);
        float y = body.y + t.size("space.6");
        c.fill(ui::Rect{body.x, y, 48.0f, 2.0f}, t.color("accent.gold"));
        y += t.size("space.4");
        const float title_h = c.line_height(ui::Face::Historic, t.size("font.xl"), "title");
        ui::label(c, ui::Rect{body.x, y, w, title_h}, saves_.empty() ? "Nessun salvataggio" : "Nessun salvataggio corrisponde alla ricerca",
                  ui::TextStyle{ui::Face::Historic, t.size("font.xl"), t.color("text.gold"), ui::Align::Start, false});
        y += title_h + t.size("space.2");
        const std::string help = saves_.empty() ? "Durante una partita: «Salva» nel menu di pausa, con un nome; F5 per il salvataggio rapido; il salvataggio automatico "
                                                  "si attiva nelle Opzioni. I file compariranno qui."
                                                : "Cambia la ricerca o il tipo: i file che non si aprono restano comunque elencati.";
        (void)ui::paragraph(c, ui::Rect{body.x, y, w, body.h}, help, ui::text_style(c, ui::Face::Ui, "font.md", "text.secondary"));
        return;
    }
    // The save chosen: kept by its file across refreshes; the first row when it is gone (deleted, filtered out).
    std::size_t chosen = load_rows_.front();
    bool found = false;
    for (const std::size_t i : load_rows_)
        if (saves_[i].path == load_selected_) chosen = i, found = true;
    if (!found) load_selected_ = saves_[chosen].path;
    const bool busy = pending_.kind != PendingKind::None;
    const bool wide = body.w >= 760.0f;
    ui::Rect list_area = body, card_area = body;
    if (wide) {
        list_area = ui::take_left(card_area, std::floor(body.w * 0.52f), t.size("space.6"));
    } else {
        list_area = ui::take_top(card_area, std::floor(body.h * 0.5f), t.size("space.3"));
    }
    const float row_h = 80.0f;
    const auto latest_names = game::latest_campaign_names(saves_);  // phase 4.8: one name per campaign in the list
    ui::list(c, "page.load.list", list_area, static_cast<int>(load_rows_.size()), row_h, [&](int i, const ui::Rect& row) {
        const std::size_t index = load_rows_[static_cast<std::size_t>(i)];
        const sim::SaveInfo& info = saves_[index];
        const game::Compatibility compat = game::save_compatibility(info);
        const std::string id = "load.save." + std::to_string(i);
        const ui::Rect box{row.x, row.y + 2.0f, row.w, row.h - 4.0f};
        const ui::Interaction in = c.interact(id, box, !busy);
        const bool on = index == chosen;
        if (on || in.hovered) c.fill(box, t.color(on ? "surface.secondary" : "surface.raised"), t.size("radius.control"));
        if (on) c.fill(ui::Rect{box.x, box.y + 6.0f, 3.0f, box.h - 12.0f}, t.color("accent.gold"));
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
        ui::label(c, ui::Rect{text.x, text.y, text.w, l1}, title, ui::text_style(c, ui::Face::UiBold, "font.md", on ? "text.gold" : "text.primary", ui::Align::Start, true));
        // Phase 4.8: the campaign first, so that the saves of one campaign read as one.
        const std::string line2 = info.loadable ? game::campaign_line(game::with_latest_name(m, latest_names), scenario_title(scenarios_, m.scenario)) + " · " + game_date_label(m.game_date)
                                                : game::utf8_path(info.path.filename());
        ui::label(c, ui::Rect{text.x, text.y + l1, text.w, l2}, line2, ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary", ui::Align::Start, true));
        const char* tone = compat.status == game::SaveStatus::Checking ? "text.secondary" : compat.status == game::SaveStatus::Current ? "status.success"
                           : compat.status == game::SaveStatus::Migrated ? "text.primary"
                           : compat.status == game::SaveStatus::Warnings ? "status.warning"
                                                                         : "status.danger";
        ui::label(c, ui::Rect{text.x, text.y + l1 + l2, text.w, l2}, compat.label + (info.loadable ? " · " + kind_text(info) : std::string()),
                  ui::text_style(c, ui::Face::Ui, "font.sm", tone, ui::Align::Start, true));
        ui::focus_ring(c, id, box);
        ui::TooltipContent tip;
        tip.title = title;
        tip.text = "Un clic lo sceglie: i dati sono a lato, «Carica» lo apre.";
        c.tooltip(id, std::move(tip));
        if (in.triggered() || (in.focused && c.focus().visible() && !on)) load_selected_ = info.path;  // choosing never loads
        if (in.focused && c.focus().visible()) {
            const int n = static_cast<int>(load_rows_.size());
            const int to = c.key(ui::Key::Down) ? std::min(i + 1, n - 1) : c.key(ui::Key::Up) ? std::max(i - 1, 0) : i;
            if (to != i) c.focus().set("load.save." + std::to_string(to), true);
        }
    });

    // The card of the save chosen: everything the file says, "Non disponibile" for what it does not.
    const sim::SaveInfo& sel = saves_[chosen];
    const sim::SaveMeta& m = sel.meta;
    const game::Compatibility compat = game::save_compatibility(sel);
    const std::string nd = "Non disponibile";
    const bool meta_read = m.format != 0;
    // Phase 4.8: the campaign (what stays the same in all its saves), then this save. Unknown origin data are said so.
    const sim::CampaignIdentity& camp = m.campaign;
    const bool has_campaign = sel.loadable && !camp.id.empty();
    std::string campaign_saves = nd;
    if (has_campaign) {
        const std::size_t count = game::saves_of_campaign(saves_, camp.id);
        campaign_saves = (count == 1 ? std::string("1 salvataggio") : std::to_string(count) + " salvataggi") + " in questo elenco";
        for (const game::CampaignGroup& g : game::group_by_campaign(saves_))
            if (g.id == camp.id && g.conflict) campaign_saves += " (attenzione: alcuni hanno un'origine diversa, forse copiati o modificati)";
        if (!campaign_identity_.id.empty() && camp.id == campaign_identity_.id && sim_) campaign_saves += " · è la campagna in corso";
    }
    const auto& o = camp.origin;
    std::string scenario_origin = nd;
    if (has_campaign && !o.scenario.empty())
        scenario_origin = scenario_title(scenarios_, o.scenario) + (o.scenario_version > 0 ? ", dati versione " + std::to_string(o.scenario_version) : ", versione non nota");
    std::vector<std::pair<std::string, std::string>> rows = {
        {"Campagna", has_campaign ? game::campaign_display_name(game::with_latest_name(m, game::latest_campaign_names(saves_)), scenario_title(scenarios_, m.scenario)) + (camp.name.empty() ? " (nome provvisorio)" : "") : nd},
        {"Stato della campagna", has_campaign ? std::string(game::campaign_status_label(camp.status)) + (camp.note.empty() ? "" : " — " + camp.note) : nd},
        {"Salvataggi collegati", campaign_saves},
        {"Nazione iniziale", !has_campaign ? nd : !o.nation_name.empty() ? o.nation_name : !o.nation.empty() ? o.nation + " (nome all'avvio non noto)" : std::string("Osservatore")},
        {"Scenario d'origine", scenario_origin},
        {"Creata il", has_campaign && !camp.created_at.empty() ? game::local_time_label(camp.created_at) : nd},
        {"Nome del salvataggio", m.name.empty() ? (sel.loadable ? game::save_title(sel) + " (nessun nome dato)" : nd) : m.name},
        {"File", game::utf8_path(sel.path.filename())},
        {"Ultima modifica", sel.modified > 0 ? modified_label(sel.modified) : nd},
        {"Data di gioco", m.game_date.empty() ? nd : game_date_label(m.game_date)},
        {"Data iniziale", sel.start_date.empty() ? nd : game_date_label(sel.start_date)},
        {"Stato corrente", !m.player_name.empty() ? m.player_name : sel.loadable ? std::string("Osservatore (nessuna nazione)") : nd},
        {"Scenario", m.scenario.empty() ? nd : scenario_title(scenarios_, m.scenario)},
        {"Seed", meta_read && !m.scenario.empty() ? std::to_string(m.seed) : nd},
        {"Formato", compat.format > 0 ? std::to_string(compat.format) + (compat.format == sim::kSaveFormat ? " (attuale)" : "") : nd},
        {"Versione del gioco", m.game_version.empty() ? nd : "AETERNUM " + m.game_version},
        {"Tipo", sel.loadable ? kind_text(sel) : nd},
        {"Dimensione", game::size_label(sel.bytes)},
    };
    if (const std::string played = game::format_play_time(m.play_seconds); !played.empty() && sel.loadable) rows.insert(rows.begin() + 10, {"Tempo di gioco", played});
    const ui::TextStyle key_style = ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary");
    const ui::TextStyle value_style = ui::text_style(c, ui::Face::Ui, "font.md", "text.primary");
    const float view_w = ui::scroll_view_width(card_area.w);
    const float key_w = std::min(150.0f, view_w * 0.36f), val_w = view_w - key_w - t.size("space.3");
    const float title_h = c.line_height(ui::Face::Historic, t.size("font.lg"), "title");
    const char* tone = compat.status == game::SaveStatus::Checking ? "text.secondary" : compat.status == game::SaveStatus::Current ? "status.success"
                       : compat.status == game::SaveStatus::Migrated ? "text.gold"
                       : compat.status == game::SaveStatus::Warnings ? "status.warning"
                                                                     : "status.danger";
    const ui::TextStyle status_style = ui::text_style(c, ui::Face::UiBold, "font.md", tone);
    const ui::TextStyle detail_style = ui::text_style(c, ui::Face::Ui, "font.sm", "text.primary");
    const ui::TextStyle warn_style = ui::text_style(c, ui::Face::Ui, "font.sm", "status.warning");
    std::vector<std::string> warns;
    for (const std::string& w : compat.warnings) warns.push_back("Avviso: " + w + ".");
    float card_h = title_h + t.size("space.3") + c.line_height(ui::Face::UiBold, t.size("font.md")) + t.size("space.1") + ui::paragraph_height(c, view_w, compat.detail, detail_style);
    for (const std::string& w : warns) card_h += t.size("space.1") + ui::paragraph_height(c, view_w, w, warn_style);
    card_h += t.size("space.4");
    for (const auto& [k, v] : rows) card_h += std::max(ui::paragraph_height(c, val_w, v, value_style), c.line_height(ui::Face::Ui, t.size("font.md"))) + t.size("space.2");
    const ui::Scroll scroll = ui::begin_scroll(c, "page.load.card", card_area, card_h);
    const ui::Rect view = scroll.view;
    float y = view.y - scroll.offset;
    ui::label(c, ui::Rect{view.x, y, view.w, title_h}, game::save_title(sel),
              ui::TextStyle{ui::Face::Historic, t.size("font.lg"), t.color("text.gold"), ui::Align::Start, true}, "load.card.title");
    y += title_h + t.size("space.3");
    ui::label(c, ui::Rect{view.x, y, view.w, c.line_height(ui::Face::UiBold, t.size("font.md"))}, compat.label, status_style, "load.card.status");
    y += c.line_height(ui::Face::UiBold, t.size("font.md")) + t.size("space.1");
    y += ui::paragraph(c, ui::Rect{view.x, y, view.w, view.h}, compat.detail, detail_style);
    for (const std::string& w : warns) {
        y += t.size("space.1");
        y += ui::paragraph(c, ui::Rect{view.x, y, view.w, view.h}, w, warn_style);
    }
    y += t.size("space.4");
    c.fill(ui::Rect{view.x, y - t.size("space.2"), view.w, t.size("border.hairline")}, t.color("line.subtle"));
    for (const auto& [k, v] : rows) {
        // Keys wrap instead of being cut: at 1280×720 «Stato della campagna» does not fit in one line.
        const float h = std::max({ui::paragraph_height(c, val_w, v, value_style), ui::paragraph_height(c, key_w, k, key_style),
                                  c.line_height(ui::Face::Ui, t.size("font.md"))});
        (void)ui::paragraph(c, ui::Rect{view.x, y, key_w, h}, k, key_style);
        (void)ui::paragraph(c, ui::Rect{view.x + key_w + t.size("space.3"), y, val_w, h}, v, value_style);
        y += h + t.size("space.2");
    }
    ui::end_scroll(c, scroll);

    // The actions of the page, bottom right, on the row of "Indietro" (drawn by the page under this area): real ones only.
    const ui::Rect actions{area.x, area.y + area.h + t.size("space.3"), area.w, ch};
    float right = actions.x + actions.w;
    {
        ui::ButtonOptions go = ui::ButtonOptions::of(ui::ButtonStyle::Primary);
        go.enabled = sel.loadable && !busy;
        go.reason = busy ? "Un'operazione è in corso." : compat.detail;
        go.description = shell_.game_in_progress() ? "Apre il salvataggio scelto, dopo una conferma: la partita in corso viene sostituita." : "Apre il salvataggio scelto.";
        go.icon = "game.load";
        const float bw = c.text_width(ui::Face::UiBold, t.size("font.md"), "Carica") + t.size("icon.md") + t.size("space.3") * 3 + 8.0f;
        right -= bw;
        if (ui::button(c, "load.do", "Carica", ui::Rect{right, actions.y, bw, ch}, go)) ask_load(sel);
        right -= t.size("space.3");
    }
    {
        ui::ButtonOptions del = ui::ButtonOptions::of(ui::ButtonStyle::Secondary);
        del.enabled = !busy && !write_job_;
        del.reason = "Un salvataggio è in corso.";
        del.description = "Elimina il file «" + game::utf8_path(sel.path.filename()) + "», dopo una conferma.";
        const float bw = c.text_width(ui::Face::UiBold, t.size("font.md"), "Elimina…") + t.size("space.4") * 2 + 8.0f;
        right -= bw;
        if (ui::button(c, "load.delete", "Elimina…", ui::Rect{right, actions.y, bw, ch}, del)) {
            delete_confirm_ = sel.path;
            delete_confirm_title_ = game::save_title(sel);
            load_notice_.clear();
        }
    }
}

// --- the Save page ------------------------------------------------------------------------------------------

void Application::draw_save_page(const ui::Rect& area) {
    ui::Context& c = *ui_;
    const ui::Theme& t = ui_theme_;
    ui::Rect body = area;
    const ui::TextStyle secondary = ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary");
    const float ch = t.size("control.standard");
    const bool busy = pending_.kind != PendingKind::None;
    // Phase 4.4: only the player's own folder: an autosave is never offered to be replaced, nor counted as a name taken.
    std::vector<sim::SaveInfo> own;
    for (const sim::SaveInfo& s : saves_)
        if (s.path.parent_path() == saves_dir_) own.push_back(s);
    if (save_name_.empty() && sim_) save_name_ = fresh_save_name();
    const game::NameCheck check = game::check_save_name(save_name_);
    const auto existing = check.ok ? game::find_save_named(own, check.name) : std::nullopt;
    std::error_code ec;
    const bool exists = check.ok && (existing.has_value() || fs::exists(game::save_path(saves_dir_, check.name), ec));
    // Phase 4.3: the game that will be written, then its name and the action.
    if (sim_) {
        const world::Nation* n = campaign_ ? campaign_->nation(sim_->state().player) : nullptr;
        // Phase 4.8: the campaign this save belongs to: its name (renamable), where it began, where it is now.
        const sim::CampaignIdentity& camp = campaign_identity_;
        {
            ui::Rect line = ui::take_top(body, std::max(c.line_height(ui::Face::Historic, t.size("font.md")), t.size("control.compact")), t.size("space.1"));
            const float bw = c.text_width(ui::Face::UiBold, t.size("font.sm"), "Rinomina") + t.size("space.3") * 2 + 8.0f;
            const ui::Rect button = ui::take_right(line, bw, t.size("space.2"));
            const ui::Rect field = ui::take_right(line, std::min(320.0f, line.w * 0.42f), t.size("space.3"));
            // Phase 4.9: a legacy campaign's name made from its state now is never shown as a name it always had.
            ui::label(c, line, (camp.name.empty() ? std::string("Campagna senza nome") : camp.name) + (campaign_name_provisional_ ? " (nome provvisorio)" : ""),
                      ui::TextStyle{ui::Face::Historic, t.size("font.md"), t.color("text.gold"), ui::Align::Start, true}, "save.campaign.name");
            ui::TextFieldOptions o;
            o.placeholder = "Nuovo nome della campagna";
            o.max_chars = game::kMaxCampaignNameChars;
            o.enabled = !busy;
            const game::CampaignNameCheck name_check = game::check_campaign_name(campaign_name_edit_);
            o.invalid = !campaign_name_edit_.empty() && !name_check.ok;
            const ui::TextFieldResult typed = ui::text_field(c, "campaign.name", field, campaign_name_edit_, o);
            if (typed.changed) campaign_rename_note_.clear();
            ui::ButtonOptions go = ui::ButtonOptions::of(ui::ButtonStyle::Secondary);
            go.enabled = !busy && name_check.ok && name_check.name != camp.name;
            go.reason = campaign_name_edit_.empty() ? "Scrivi il nuovo nome nel campo." : name_check.ok ? "È già il nome della campagna." : name_check.reason;
            go.description = "Cambia solo il nome mostrato: identità, scenario e partita restano gli stessi.";
            if (ui::button(c, "campaign.rename", "Rinomina", button, go) || (typed.submitted && go.enabled)) {
                std::string why;
                campaign_rename_ok_ = game::rename_campaign(campaign_identity_, campaign_name_edit_, why);
                campaign_rename_note_ = campaign_rename_ok_ ? std::string() : why;
                if (campaign_rename_ok_) {
                    campaign_name_edit_.clear();
                    campaign_name_unsaved_ = true;  // phase 4.9: said until a save carries it, and before leaving the game
                    campaign_name_provisional_ = false;
                }
            }
        }
        const auto& o = camp.origin;
        const std::string start = o.start_date.empty() ? std::string("data iniziale non nota") : "iniziata il " + game_date_label(o.start_date);
        const std::string initial = !o.nation_name.empty() ? o.nation_name : !o.nation.empty() ? o.nation + " (nome iniziale non noto)" : std::string("come osservatore");
        const std::size_t count = game::saves_of_campaign(saves_, camp.id);
        const std::string origin = start + (o.nation.empty() && o.nation_name.empty() ? " " : " con ") + initial + " · " +
                                   scenario_title(scenarios_, o.scenario.empty() ? options_.campaign : o.scenario) + " · ora: " +
                                   (n ? n->name : std::string("Osservatore")) + ", " + sim::format_it(sim_->state().date()) + " · " +
                                   (count == 1 ? std::string("1 salvataggio") : std::to_string(count) + " salvataggi");
        ui::label(c, ui::take_top(body, c.line_height(ui::Face::Ui, t.size("font.sm")), t.size("space.1")), origin,
                  ui::text_style(c, ui::Face::Ui, "font.sm", "text.secondary", ui::Align::Start, true), "save.current");
        // One line: a refused name, else a rename not yet in a file, else a campaign that is not complete.
        std::string note;
        const char* tone = "status.warning";
        if (!campaign_rename_note_.empty()) note = campaign_rename_note_, tone = "status.danger";
        else if (campaign_name_unsaved_) note = "Nuovo nome non ancora salvato: lo scrive il prossimo salvataggio, anche automatico. Uscendo prima, si perde.";
        else if (camp.status != sim::CampaignStatus::Complete) note = std::string("Campagna ") + game::campaign_status_label(camp.status) + ".";
        if (!note.empty())
            ui::label(c, ui::take_top(body, c.line_height(ui::Face::Ui, t.size("font.sm")), t.size("space.1")), note,
                      ui::text_style(c, ui::Face::Ui, "font.sm", tone, ui::Align::Start, true), "save.campaign.note");
        body.y += t.size("space.2"), body.h -= t.size("space.2");
        // Phase 4.4: the autosaves in one line (on or off, the last one, in progress, the last error).
        ui::label(c, ui::take_top(body, c.line_height(ui::Face::Ui, t.size("font.sm")), t.size("space.3")), autosave_status(),
                  ui::text_style(c, ui::Face::Ui, "font.sm", autosave_error_.empty() ? "text.secondary" : "status.warning", ui::Align::Start, true), "save.autosave");
    }
    {
        ui::Rect head = ui::take_top(body, std::max(c.line_height(ui::Face::UiBold, t.size("font.md")), t.size("control.compact")), t.size("space.1"));
        const float nw = c.text_width(ui::Face::UiBold, t.size("font.sm"), "Nuovo salvataggio") + t.size("space.3") * 2 + 8.0f;
        ui::ButtonOptions fresh = ui::ButtonOptions::of(ui::ButtonStyle::Quiet);
        fresh.enabled = !busy;
        fresh.description = "Un nome nuovo, proposto dalla nazione e dalla data: salvando si crea un altro file.";
        if (ui::button(c, "save.new", "Nuovo salvataggio", ui::take_right(head, nw, t.size("space.3")), fresh)) {
            save_name_.clear();  // the suggestion comes back on the next frame
            save_result_.clear();
            c.focus().set("save.name", false);
        }
        ui::label(c, head, "Nome del salvataggio", ui::text_style(c, ui::Face::UiBold, "font.md", "text.primary"));
    }
    {
        ui::Rect line = ui::take_top(body, ch, t.size("space.2"));
        const std::string label = exists ? "Sovrascrivi…" : "Salva";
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
        go.description = exists ? "Esiste già un salvataggio con questo nome: verrà chiesto se sovrascriverlo." : "Scrive la partita in un file nuovo.";
        go.icon = "game.save";
        if ((ui::button(c, "save.do", label, button, go) || (typed.submitted && check.ok && !busy))) {
            if (exists) {
                // The file that is there, by its own name: "roma" replaces "Roma.json", never a second file beside it.
                save_replace_ = existing ? game::utf8_path(own[*existing].path.stem()) : check.name;
                save_replace_confirm_ = true;
                save_replace_version_ = game::file_version(game::save_path(saves_dir_, save_replace_));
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
        else if (exists) note = "Esiste già «" + (existing ? game::utf8_path(own[*existing].path.filename()) : check.name + ".json") + "»: salvando verrà chiesto se sovrascriverlo.", colour = "status.warning";
        else note = "Il file sarà «" + check.name + ".json» nella cartella dei salvataggi.";
        const ui::TextStyle st = ui::text_style(c, ui::Face::Ui, "font.sm", colour);
        (void)ui::paragraph(c, ui::take_top(body, ui::paragraph_height(c, body.w, note, st), t.size("space.4")), note, st);
    }
    // The saves already there: a manual one can be chosen to be replaced (its name goes in the field).
    ui::label(c, ui::take_top(body, c.line_height(ui::Face::UiBold, t.size("font.md")), t.size("space.2")), "Salvataggi esistenti",
              ui::text_style(c, ui::Face::UiBold, "font.md", "text.gold"));
    const float row_h = 56.0f;
    const auto latest_names = game::latest_campaign_names(saves_);
    if (own.empty()) {
        (void)ui::paragraph(c, body, "Nessuno ancora in " + game::utf8_path(saves_dir_) + ".", secondary);
    } else {
        ui::list(c, "page.save.list", body, static_cast<int>(own.size()), row_h, [&](int i, const ui::Rect& row) {
            const sim::SaveInfo& info = own[static_cast<std::size_t>(i)];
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
            const bool this_campaign = !campaign_identity_.id.empty() && info.meta.campaign.id == campaign_identity_.id;
            const std::string detail = info.loadable ? (this_campaign ? "Questa campagna · " + (info.meta.player_name.empty() ? std::string("Osservatore") : info.meta.player_name)
                                                                      : game::campaign_line(game::with_latest_name(info.meta, latest_names), scenario_title(scenarios_, info.meta.scenario))) + " · " +
                                                           game_date_label(info.meta.game_date) + " · salvato il " + game::local_time_label(info.meta.saved_at)
                                                     : info.problem;
            ui::label(c, ui::Rect{inner.x, inner.y + l1, inner.w, inner.h - l1}, detail,
                      ui::text_style(c, ui::Face::Ui, "font.sm", info.loadable ? "text.secondary" : "status.danger", ui::Align::Start, true));
            ui::focus_ring(c, id, box);
            ui::TooltipContent tip;
            if (choosable) {
                tip.title = "Sovrascrivi «" + title + "»";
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
